// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "slot_handler.h"
#include "unknown_26e370.h"
#include "unknown_11cc90.h"
#include "units.h"
#include "unknown_26b230.h"
#include "unknown_0259a0.h"
#include "unknown_1f9240.h"
#include <string.h>
#include "unknown_0d0690.h"
#include <float.h>

static __forceinline long real_to_long(real value);

/* the slot tests 0x5f, 0x60, 0x5e, 0x4d, 0x4e and 0x4f, and slot type 0x4c */

struct s_slot_4c
{
	s_slot_header header;
	byte unknown0c[4];
	long element_index;
	byte unknown14[0x1c - 0x14];
	long unknown1c;
	short seat_index;
	byte flags;
	byte unknown23;
	short unknown24;
	byte unknown26[2];
	real unknown28;
	real unknown2c;
	byte unknown30[0x34 - 0x30];
	point3f point;
};

short __stdcall function_1b94c0(long actor_index, s_slot *slot);
short __stdcall function_1b9500(long actor_index, s_slot *slot);
short __stdcall function_1b9540(long actor_index, s_slot *slot);
short __stdcall function_1b9640(long actor_index, s_slot *slot);
short __stdcall function_1b9890(long actor_index, s_slot *slot);
short __stdcall function_1b99d0(long actor_index, s_slot *slot);
short __stdcall function_1b9fc0(long actor_index);
short __stdcall function_1ba4e0(long actor_index, s_slot *slot, bool active);
long __stdcall function_1ba090(long actor_index, s_slot *slot);
void __stdcall function_1ba3f0(long actor_index, s_slot *slot, s_slot_target_list *list);
bool __stdcall function_1ba5c0(long actor_index, s_slot *slot, long index);
short __stdcall function_1bb3a0(long actor_index, long joint_index, long a, long b);
short __stdcall function_1b2ff0(long actor_index);
void *function_1e5240(long actor_index);
short __stdcall function_c8b80(long object_index, s_object_seat *seats, short maximum_count);

/* how the actor's character uses its weapon (unknown_1e1f20.h) */
struct s_character_weapon_1b9
{
	byte unknown00[0x10];
	real unknown10;
};
short __stdcall function_1bcc90(long actor_index);

/* a seat of a vehicle's tag (0xb0 bytes) */
struct s_vehicle_seat_definition
{
	s_seat_definition_flags flags;
	byte unknown04[0x88 - 0x4];
	real unknown88;
	real unknown8c;
	byte unknown90[0xb0 - 0x90];
};

/* the vehicle tag's flags at +0x1ec */
struct s_vehicle_tag_flags
{
	dword unknown0 : 11;
	dword bit11 : 1;
	dword unknown12 : 20;
};

struct s_vehicle_tag_view
{
	byte unknown000[0xbc];
	byte flagsbc;
	byte unknownbd[0x1c8 - 0xbd];
	long seat_count;
	s_vehicle_seat_definition *seats;
	byte unknown1d0[0x1ec - 0x1d0];
	s_vehicle_tag_flags flags1ec;
	short unknown1f0;
};


struct s_player_view
{
	byte unknown000[0xc0];
	char team;
	byte unknown0c1[0x21c - 0xc1];
};

point3f *function_b9dd0(long object_index, point3f *result);
real function_30bf0(vector3f *v);
real function_11cc90(vector2f const *a, vector2f const *b);

/* an element of g_502424 as slot type 0x4c sees it */
struct s_4c_element
{
	byte unknown00[0x7c];
	short unknown7c;
	byte unknown7e[2];
	long object_index;
	bool unknown84;
	byte unknown85;
	bool unknown86;
};

inline void object_seat_unreserve(s_slot_object_view *object, long seat_index)
{
	if (seat_index >= 0 && seat_index < 32)
		object->unknown3b4 &= ~(1 << seat_index);
}

/* the outermost vehicle carrying the object */
// @retail 0x1b8c80
long function_1b8c80(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get(object_index);

		if (object->type != 1)
			break;
		result = object_index;
		object_index = object->parent_index;
	}
	return result;
}

// @retail 0x1b8cc0
short function_1b8cc0(long object_index, long *seat_object_index)
{
	s_object_seat seats[0x40];
	short result = NONE;
	long seat_object = NONE;
	short count = 0;

	function_c8a40(function_1b8c80(object_index), seats, &count, 0x40);
	for (short i = 0; i < count; i++)
	{
		if (TEST_FIELD_BIT(seats[i].definition->flags.bit2))
		{
			result = i;
			seat_object = seats[i].object_index;
			break;
		}
	}
	if (seat_object_index)
		*seat_object_index = seat_object;
	return result;
}

// @retail 0x1b8d40
long function_1b8d40(long object_index)
{
	long result = NONE;
	long seat_object_index = NONE;
	long vehicle_index = function_1b8c80(object_index);
	short seat_index = function_1b8cc0(vehicle_index, &seat_object_index);

	if (seat_object_index != NONE && seat_index != NONE)
		result = function_c8f60(seat_object_index, seat_index);
	return result;
}

// @retail 0x1b8d80
bool function_1b8d80(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	s_actor_view *actor = actor_get(actor_index);
	s_object_header_view *header = object_header_get(object_index);

	if (header->type == 1)
	{
		s_slot_object_view *object = (s_slot_object_view *)header->object;

		if (seat_index >= 0 && seat_index < 32)
		{
			dword mask = 1 << seat_index;

			if (object->unknown3b0 & mask)
				return true;
			if (!ignore_reserved && (object->unknown3b4 & mask))
				return true;
		}
	}
	if (actor->unknown024 != NONE && !team_is_enemy(actor->unknown024, 1))
	{
		for (short i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			s_ai_player *entry = &g_4f55cc[i];

			if (entry->player_index != NONE && entry->unit_index == object_index && entry->unknown08 == seat_index &&
				entry->unknown0a > 0)
			{
				return true;
			}
		}
	}
	if (actor->unknown2f2 > 0 && actor->unknown2e8 == object_index && actor->unknown2ec == seat_index)
		return true;
	return false;
}

// @retail 0x1b8eb0
bool function_1b8eb0(long actor_index, long object_index, short seat_index, bool ignore_reserved)
{
	bool result = false;

	if (function_c8f60(object_index, seat_index) == NONE &&
		!function_1b8d80(actor_index, object_index, seat_index, ignore_reserved))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (actor->unknown018 != NONE && function_c8200(actor->unknown018, object_index, seat_index))
			result = true;
	}
	return result;
}

/* whether one of the object's seats is free for the actor: false as soon as a listed vehicle is flagged
   at +0x3b4 or a hostile occupant is found */
// score 3 (was 3): at the 0xc8200 call (now in retail's (unit, object, seat) order, which loads
// the unit last as retail) ours reloads the seat pointer into ECX and reads the object at once;
// retail reloads it into EAX and loads the seat index in between. Before the reorder ours loaded
// the unit index first. Round 23: the other parameter orders 3/4/4/2 (the last, (object, unit,
// seat), loses 0x11b0c0's match); flag tested through seats[i] 82; actor lookup at the call 135;
// seat pointer 100; nested 0xc8200 test 3; actor after result 3; named actor team 3; seat array
// declared first 3; plain bitfield test 69. Round 70: one result with `break` for
// the two rejections, bool result and the seat count from 0xc8b80 (retail inlines it) gave the
// shrink-wrapped ebp/esi saves (109 -> 3); 0xc8b80 alone 109, bool alone 117, without 0xc8b80 7
// (harness), long result 48 (harness); every 0xc8200 parameter order 4-27 (harness); nested
// c8200 test 3; actor declared after result 3; unit index local 122; named seat index 78; seat
// pointer 71; named seat object 71 and occupant test inverted 46 (harness).
// Round 270: complete seat snapshot 121; reused object/seat/both snapshots 75/104/137;
// named hostile/reservation/both decisions 3/3/3; native tag receiver 3. Restored.
// Round 252: eligibility accumulated with logical OR 43, bitwise OR 31, conditional 3;
// named eligibility 3; actor at every use 116 (matched caller lost); read-only actor,
// read-only flags, both 3/3/3. Original complete body restored.
// Round 42: unit/seat/object/paired field-address locals 3/3/3/3; const actor pointer 3;
// read-only full definition 3; separate occupied flag 62; read-only count 3. Restored.
// Round 56 (lane 9, fast): the definition pointer itself kept and its flags read at the test 3; the
// 0xc8200 test nested under `!function_1b8d80(...)` 3; `result |= function_c8200(...)` there 31; the
// c8200 arguments read through `(&seats[i])->` 3; a block-scoped seat pointer for the c8200 arguments 73
// (380 bytes). A one-file LTCG harness is not exact here (349-361 bytes).
// Round 54 (m3 lane 11, fast; 0xc8200 now matches): the count from a direct 0xc8a40 call 3; `if (bit11)
// continue;` with the occupant code unnested 3; the definition-flags pointer declared after the object block 84;
// the loop index at function scope 3; last_object_index declared after the seat array 3 (a repeat); a `long`
// count 121 (390 bytes); the occupant's object in a named pointer for the team read 3.
// Round 124: actor declared after the last-object local/seat array/count 3/3/116; object and team
// rejections inverted 3/3; object and team tests nested 3/3; the else-if split into an else 3. Restored.
// Round 34 (lane 17, fast): occupant declared at the loop top 3; team compare written actor-first 4;
// occupant test as `== NONE` with the team arm in the else 49; last_object_index stored before the
// object test 8; result declared after the count 52 (366 bytes). Restored.
// Round 169 (lane 4, fast): occupant renamed 3; `continue` closing the occupant arm with the reservation
// test unnested 3; the reservation result in a named bool 3; `continue` when reserved, c8200 test after 3;
// the bit11 skip as `continue` (a repeat) 3; the loop as `while` with the increment at its end 3; a 600 s
// fast annealing permuter run: 25 tries, its reduced image scores the original 112, none below 3. Restored.
// Round 85 (fast, 0xc8200 matched): 0xc8200's parameter orders again, at its definition, declaration and
// all five calls: (unit, seat, object) 3 (0x11ade0, 0x1b8eb0 lost), (object, unit, seat) 2 (0x11b0c0 lost;
// the unit load then moves ahead of the object load), (object, seat, unit) 3 (0x11b0c0 lost), (seat, unit, object) 4,
// (seat, object, unit) 4; last_object_index as the 0xc8200 object argument 69, as all three calls' 128
// (358 bytes); the definition read at the test without its local 84; object or occupant at function scope 3/3.
// Round 172 (m3 lane 4, fast): (object, seat, unit) again (definition, declaration, five calls): the
// seat-pointer reload then takes EAX as retail but the unit load moves from last to second, 3 (0x11b0c0
// lost, its unit/object moves swapped); `long i` 127 (361 bytes); a fresh actor lookup at the 0xc8200 call
// 135 (399 bytes); `last_object_index != seats[i].object_index` 4; the seat's object index named at the
// loop top for the object test, the store, 0xc8f60 and 0x1b8d80 3 (same code); `dword last_object_index` 3;
// `object->unknown3b4 != 0` 3. Restored.
// Round 156 (m3 lane 6): the seat index named in the unoccupied arm for both calls 78 (fast); the seat's object index
// named there 74 (fast). LTCG one-file harness (this file, units.cpp, unit_object_type.cpp, unknown_1c9830.cpp and the
// ballast reproduce 3): 45 combinations of declaration order, flags-pointer placement, `long i`, `(&seats[i])->`
// arguments, a unit local and else-if/nested/else forms best 3 (declaration-order shuffles 5-107); 0xc8200's result in
// a named bool 3; the seat's object index named at the loop top for every use including 0xc8200 69. Probes: a constant
// unit or seat argument still reloads the seat pointer into ECX.
// Round 157 (m3 lane 6, harness): our reload of the spilled `&seats[i]` returns to its home register ECX; retail's goes to
// EAX with the seat-index load between. A seat pointer at the loop top for the 0xc8200 arguments 69 (fast 73 at 380 bytes; the
// pointer takes EBP, frame 0x310), for every use 84; a reference for every use 84; the pointer for both unoccupied-arm calls 82; the
// 0xc8200 test nested under the 0x1b8d80 test 3 (fast 3); a short seat index local for both unoccupied-arm calls 70.
// Round 224 (m3 lane 3, fast): a seat pointer declared at the loop top and used only for the 0xc8200 object
// argument (the seat index still through seats[i]) 3 (same code); a `long *` to the seat's object index used only
// there 3 (same code); the loop-top seat pointer for every object-index read and the definition 25; the 0xc8200
// result as `result = c8200(...) ? true : result` under the 0x1b8d80 test 3; the loop test as `count > i` 5; the
// occupant looked up again for the team read instead of a local 67 (387 bytes).
// Round 156 (m3 lane 8, fast): 1-8 unused initialised locals at the top or at the loop-body top all 3 (no numbering
// tie); the seat index named at the top of the bit11 block for all three calls 78, the seat's object index there 74
// (both repeats of round 156 lane 6), both 137 (349 bytes); the 0xc8200 test ahead of the 0x1b8d80 test 40 (383 bytes);
// 0xc8200 nested under the 0x1b8d80 test with its own `result = true` 3 (same code); a walking seat pointer advanced
// at the body's end for every seat read 130 (360 bytes); the two rejections as direct `return false` 118 (365 bytes);
// `result = false;` assigned just before the loop 52 (366 bytes, round 34's code).
// Round 175 (m3 lane 5, fast with 0xc8200 0xc8b80 0xc8f60 0x1b8d80 0x1df560 0x11b0c0 0x11ade0 0x1b8eb0): retail's setup is
// the plain last-to-first order of (unit, object, seat) with the reload lifted above the seat load: seat into DX, the saved
// seat address into the first free register (EAX) and through it, the unit into ECX. Ours reads the object argument first,
// through ECX, in every form: an unsigned conversion on the object argument 3 (same code); the object index in a local
// just before the call 3 (same code); the seat index in a short local just before the call 33 (381 bytes: the seat is then
// zero-extended and loaded last, the object still first through ECX); both locals 33; a function-scope seat pointer set at
// the loop top for the object argument 3 (same code); the seat pointer kept in a local record ahead of the seat list, read
// back for the object argument, 17 (the store moves ahead of the object read at the loop top, the reload still ECX).
// tools/permute.py with the eight callers and callees as `--context` (its reduced image then scores 3, not round 169's
// 112): 78 tries in 900 s, 17 at 3, none below.
// Round 176 (m3 lane 6, fast, base fast 3): a loop-top `&seats[i]` pointer used only for the 0xc8200 seat argument 73
// (380 bytes), only for the 0x1b8d80 arguments 74, only for the 0xc8f60 arguments 94, only for the object test, lookup
// and store 102 (392 bytes), for the object arguments of both unoccupied-arm calls 94 (382 bytes). Also: 0xc8200 nested
// under the 0x1b8d80 test with the unit read into a block-scoped local just before the call 3 (the seat-pointer reload now
// takes EAX and the seat loads between it and the object read, as retail, but the unit load moves first: `mov ecx,
// [edi + 0x18]` ahead of the seat); the occupied-object rejection alone as `return false` 102 (391 bytes); the hostile-team
// rejection alone as `return false` 118 (391 bytes). Restored.
// Round 101 (m3 lane 11, fast with 0x1b8eb0/0x1b9640/0x1b99d0/0x11b0c0/0x11ade0, all MATCH): a seat pointer declared at
// the top of the bit11 block for all three calls' arguments 103 (363 bytes, frame 0x310); a loop-top seat pointer for the
// definition and the object block (test, lookup, store) 99 (389 bytes); a loop-top pointer for the c8f60 and c8200 object
// arguments 100 (390 bytes); for the c8f60 object argument alone 100 (390 bytes); for the 0x1b8d80 object argument alone
// 94 (382 bytes); re-measure of the loop-top pointer for every object-index read and the definition 25 (379 bytes: the
// c8200 setup keeps `mov ecx, [esp + 0x20]; mov eax, [ecx]` ahead of the seat load). Reading: in every form ours issues the
// dependent load right after the reload of the spilled seat address, where retail puts the seat load between them, as if
// retail's [esp + 0x20] were a memory-resident variable the scheduler sees rather than a spill reload. Restored.
// Round 122 (m3 lane 16, fast): the unit index read into a local at the top of the unoccupied arm's else block 58 (387 bytes,
// the unit loaded ahead of the 0x1b8d80 call and kept in a stack slot); last_object_index as the 0x1b8d80 object argument 95
// (383 bytes); the unoccupied arm as a separate `if (occupant == NONE && ...)` after the occupant block 3 (same code); a short
// seat index named at the loop top for all three calls 104 (358 bytes); a 1800 s fast annealing permuter run (seed 122, the
// eight callers and callees as context, base the c8200 test nested under the 0x1b8d80 test, 3, same code): 152 tries, none
// below 3. Restored.
// Round 89 (m3 lane 2, fast with 0x1b8eb0/0x11b0c0/0x11ade0): the occupant's team as `long` 5 (a long
// compare); the occupied-vehicle test looking the object up at each use 3 (same code); the unoccupied arm
// nested under the reservation test with the unit, then the vehicle, in named locals before the 0xc8200 call 4
// (the reload goes to EDX); the reservation mask tested before the object type 8; the unoccupied arm first,
// closed by `continue`, the team test unnested 49. Diagnostic: a probe global store before the return 72
// (409 bytes; the reload stays ECX). Reading: 0x1b8d80 takes the seat in BX, so EBX holds the seat from the
// 0xc8f60 call on; retail's reload into EAX with the seat load scheduled before the dereference looks like
// the unit's ECX being reserved before the object is set up, with the unit load later sunk below it. Restored.
// Round 94 (m3 lane 2, fast with 0x1b8eb0/0x11b0c0/0x11ade0, all matched throughout): trivial inline accessors at
// the 0xc8200 call (no code of their own): the object through `seat_object(&seats[i])` 3 (same code), through
// `seat_object_at(seats, i)` 3, through a const-reference accessor 3; the seat through an accessor returning `short`
// 33 (the seat is zero-extended, branches move); object and seat accessors 33; the unit through an accessor (pointer,
// reference or force-inline) 3: the reload then takes EAX as retail, but the unit load moves first (round 176's
// block-local unit, same code); the unit accessor returning `long const &` 3 (same code as the body); unit and object
// accessors together 4; the seat through an accessor returning `short const &` 3 (same code), with the unit accessor
// 3, with the object accessor 3. Restored.
// M3 lane 15 r96 (fast with 0x1b8eb0/0x11b0c0/0x11ade0, which stay matched): a redundant `if (0 < count)` guard around the
// loop 101 (388 bytes); a trivial inline accessor for the 0x1b8d80 object argument 3 (same code); a `const &` to the seat in
// an else block for both unoccupied-arm calls 99 (368 bytes); the unit index read once at function scope with `unknown3b4
// != 0` 109 (389 bytes); both unoccupied-arm tests through an inline helper taking the seat by `const &` 95 (frame 0x310: the
// seat address is no longer spilled, its fields read through ESI). Restored.
// Round 118 (m3 lane 10, fast with 0x1b8eb0/0x11b0c0/0x11ade0, all matched each time): a pointer local to the
// seat-index field at the bit11 block top for all three calls 3 (same code); a forceinline helper taking (unit, seat
// pointer) for the 0xc8200 test 74 (frame 0x310, 380 bytes); a `const &` to seats[i] at the bit11 block top for all
// three calls' arguments 103 (363 bytes); pointer locals to both the object-index and seat-index fields there 102 (392
// bytes); the seat-index field pointer with 0xc8200 nested under the 0x1b8d80 test and a block-local unit index 3
// (reload EAX as retail, but the order is reload, unit, seat, object where retail has reload, seat, object, unit).
// Restored.
// Round 117 (m3 lane 11, fast with 0x1b8eb0/0x11b0c0/0x11ade0/0xc8200/0x1b8d80/0xc8f60/0x1df560, all matched each time): a
// `long const &` bound to the seat's object index in the innermost block and passed to 0xc8200 3 (same code); a `short
// const &` bound to the seat index there 3 (same code); an `s_object_seat const &` bound to seats[i] there for both
// arguments 73 (380 bytes, the block-scoped pointer's code); a loop-top seat pointer with its address taken (`(void)&seat;`)
// for the object argument 3 (same code); that pointer read through a `s_object_seat *const *` at the call 3 (same code).
// Diagnostics: with `last_object_index` (a plain stack operand) as the object argument the setup loads seat, object, unit,
// last to first; with the definition-flags pointer declared after the object block (round 54's 84 form) the seat address is
// first formed in EAX at the loop top and the 0xc8200 setup is retail's four instructions exactly. So the reload returns
// to the register the address was formed in, and from EAX the arguments load last to first; retail forms the address in
// ECX (EAX holds the scaled index there) and still reloads it into EAX, as if the stored address and the reloaded
// pointer were two values. Restored.
// M3 lane 15 r101 (fast with 0x1b8eb0/0x11b0c0/0x11ade0, all matched each time): the vehicle reservation test through an
// inline helper taking the object index 3 (same code); the hostile-team test through an inline (team, other team) helper
// 54 (first difference +0x61); the 0xc8200 call through an inline helper taking (actor, object, seat) 33 (381 bytes: the
// seat is widened); the whole seat definition as the loop-top pointer, tested as `definition->flags.bit11`, 3 (same code);
// a `const &` to the seat in an else block for the 0x1b8d80 arguments and the 0xc8200 seat, the 0xc8200 object still
// indexed, 99 (368 bytes). Restored.
// @retail 0x1b8f30
bool function_1b8f30(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	long last_object_index = NONE;
	s_object_seat seats[0x40];
	short count = function_c8b80(object_index, seats, 0x40);

	for (short i = 0; i < count; i++)
	{
		s_seat_definition_flags *definition = &seats[i].definition->flags;

		if (seats[i].object_index != last_object_index)
		{
			s_slot_object_view *object = object_get(seats[i].object_index);

			if (object->type == 1 && object->unknown3b4)
			{
				result = false;
				break;
			}
			last_object_index = seats[i].object_index;
		}
		if (!TEST_FIELD_BIT(definition->bit11))
		{
			long occupant = function_c8f60(seats[i].object_index, seats[i].seat_index);

			if (occupant != NONE)
			{
				s_slot_object_view *occupant_object = object_get(occupant);

				if (occupant_object->team != actor->unknown024 && function_1df560(occupant_object->team, actor->unknown024))
				{
					result = false;
					break;
				}
			}
			else if (!function_1b8d80(actor_index, seats[i].object_index, seats[i].seat_index, false) &&
				function_c8200(actor->unknown018, seats[i].object_index, seats[i].seat_index))
			{
				result = true;
			}
		}
	}
	return result;
}

/* false when an enemy of the actor rides the object */
// @retail 0x1b90b0
bool function_1b90b0(long actor_index, long object_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;

	for (long child_index = object_get(object_index)->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == 0 && child->unknown1fc != NONE)
		{
			short team = 0;

			if (child->actor_index != NONE)
				team = actor_get(child->actor_index)->unknown024;
			else if (child->player_index != NONE)
				team = ((s_player_view *)g_4e8c24->data)[child->player_index & 0xffff].team;
			result = !function_1df560(team, actor->unknown024);
			if (!result)
				break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

/* the player riding the object */
// @retail 0x1b9190
long function_1b9190(long object_index, long *rider_index)
{
	long result = NONE;
	s_slot_object_view *object = object_get(object_index);

	if (rider_index)
		*rider_index = NONE;
	for (long child_index = object->first_child_index; child_index != NONE; )
	{
		s_slot_object_view *child = object_get(child_index);

		if (child->type == 0 && child->player_index != NONE)
		{
			result = child->player_index;
			if (rider_index)
				*rider_index = child_index;
			break;
		}
		child_index = child->next_object_index;
	}
	return result;
}

PRIVATE __forceinline void function_1b9201(long arg_0, vector3f *arg_1)
{
	s_slot_object_view *local_0 = object_get(arg_0);

	if (local_0->parent_index == NONE)
		*arg_1 = local_0->forward;
	else
		matrix_transform_vector(object_node_matrix(object_get(local_0->parent_index), local_0->parent_node), &local_0->forward, arg_1);
}

// @retail 0x1b9200
bool function_1b9200(long object_index, long prop_index)
{
	s_slot_object_view *object = object_get(object_index);
	s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_4e3b44[object->tag_index & 0xffff].bytes;
	bool result = false;

	if (prop_index != NONE && tag->unknown1f0 == 6 && object->parent_index == NONE)
	{
		/* Each arm sets the result: with one store ahead of the test the scan's
		   count and index trade registers and the cleared seat takes its own zero. */
		if (tag->flagsbc & 1)
		{
			result = true;
		}
		else
		{
			s_vehicle_seat_definition *seat = NULL;

			result = true;
			for (short i = 0; i < tag->seat_count; i++)
			{
				if (TEST_FIELD_BIT(tag->seats[i].flags.bit3))
					seat = &tag->seats[i];
			}
			if (seat)
			{
				s_prop_state_view *state = prop_node_state(prop_node_get(prop_index));
				point3f position;
				vector3f forward;

				function_b9dd0(object_index, &position);
				function_1b9201(object_index, &forward);
				forward.k = 0.0f;
				if (function_30bf0(&forward) > 0.0f)
				{
					vector3f direction;

					direction.i = state->position.x - position.x;
					direction.j = state->position.y - position.y;
					direction.k = 0.0f;
					if (function_30bf0(&direction) > g_45dbd8)
					{
						real angle = function_11cc90((vector2f *)&forward, (vector2f *)&direction);

						if (angle <= seat->unknown88 || angle > seat->unknown8c)
							result = false;
					}
				}
			}
		}
	}
	return result;
}

// @retail 0x1b9420
bool function_1b9420(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool volatile result = false;

	if (actor->unknown086 >= 3)
		return true;

	s_object_child_iterator iterator;

	function_d0620(&iterator, actor->unknown26c);
	if (function_d0690(&iterator))
	{
		do
		{
			if (object_get(iterator.child_index)->player_index != NONE)
				return true;
		} while (function_d0690(&iterator));
		return result;
	}
	return result;
}

// @retail 0x1b94c0
short __stdcall function_1b94c0(long actor_index, s_slot *slot)
{
	short result = g_46fbe4;

	if (function_1b9420(actor_index) && function_1b2ff0(actor_index) > 0)
		result = 0x6d;
	return result;
}

// @retail 0x1b9500
short __stdcall function_1b9500(long actor_index, s_slot *slot)
{
	short result = g_46fbe4;

	if (function_1b9420(actor_index) && function_1bcc90(actor_index) > 0)
		result = 0x6b;
	return result;
}

/* the vehicle's entry in the actor's character tag says when the actor
   wants to be in it */
// @retail 0x1b9540
short __stdcall function_1b9540(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *vehicle = object_get(actor->unknown26c);
	s_tag_element *element = function_1e5450(actor_index, vehicle->tag_index);
	bool wanted = actor->unknown5d4;

	if (element && actor->prop_index != NONE)
	{
		if (wanted)
		{
			real elapsed = (real)(g_510c54->game_time - actor->unknown2f8) * g_510c54->rate;

			if (element->unknowna8 > elapsed)
			{
				wanted = true;
			}
			else if (elapsed > element->unknownac)
			{
				wanted = false;
			}
			else
			{
				s_character_weapon_1b9 *weapon = (s_character_weapon_1b9 *)function_1e5240(actor_index);

				if (weapon && prop_node_get(actor->prop_index)->unknown28 > weapon->unknown10)
					wanted = false;
			}
		}
		else if (vehicle->unknown100 > element->unknowna4)
		{
			wanted = true;
			actor->unknown2f8 = g_510c54->game_time;
		}
	}
	else
	{
		wanted = false;
	}
	actor->unknown44a = wanted;
	actor->unknown449 = wanted;
	return g_46fbe4;
}

// @retail 0x1b9fc0
short __stdcall function_1b9fc0(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->unknown858 == NONE)
	{
		s_slot_entry_iterator iterator;

		iterator.actor_index = actor_index;
		iterator.reference.unknown2 = 0x4c;
		iterator.reference.unknown0 = NONE;
		while (function_26f0c0(&iterator))
		{
			s_4c_element *element = (s_4c_element *)element_502424_get(actor->memory[iterator.reference.unknown0].unknown4);

			if (!element->unknown86)
			{
				if (actor->unknown26c != NONE)
				{
					if (actor->unknown266 && actor->unknown26c == element->object_index)
						result = 3;
				}
				else if (actor->unknown328 < 10)
				{
					result = 3;
				}
			}
		}
	}
	return result;
}

// @retail 0x1ba3f0
void __stdcall function_1ba3f0(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_slot_4c *state = (s_slot_4c *)slot;

	if (state->unknown1c != NONE && state->seat_index != NONE)
		object_seat_unreserve(object_get(state->unknown1c), state->seat_index);

	s_4c_element *element = (s_4c_element *)list;

	if (element->object_index != NONE && element->unknown7c == 1)
	{
		short count = 0;
		s_object_seat seats[0x40];

		function_c8a40(element->object_index, seats, &count, 0x40);
		if (count > 0)
		{
			s_object_seat *seat = seats;
			long local_0 = (word)count;
			do
			{
				s_object_header_view *header = object_header_get(seat->object_index);

				if (header->type == 1)
					object_seat_unreserve((s_slot_object_view *)header->object, seat->seat_index);
				seat++;
			}
			while (--local_0);
		}
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// score 6 (was 6): retail loads the slot pointer into ECX before the actor
// index is masked, ours loads it after the actor lookup and after the branch
// that tests the actor, so the two builds are one instruction out of step.
// This round: slot data block 29, without barrier 50, actor-first 31;
// const actor 6; const state without barrier 44; data block/const actor
// without barrier 50; const data state 29; actor object reference 6.
// Round 23: the slot read once through its address before or after the
// actor lookup 6/6, the same without the barrier 44/44; the barrier before
// the actor lookup 44, at the head of the NONE block 43, first 44.
// Round 56 (lane 9, one-file LTCG harness, exact here): actor, barrier, then the state 6; no state local
// (the slot cast at each use) 6, without the barrier 41; the point copied through a pointer to it 6;
// the state declared `register` (as 0x1b8070's) 6, without the barrier 41, actor first without it 41.
// Without the barrier the only causes are the slot load (retail: entry block) and, from it, our register
// compare of +0x26c where retail compares memory (ECX is busy there).
// Round 54 (m3 lane 11, fast): without the barrier, `byte flags` read at the top 44, `point3f const *point` at the
// top 44, an early return for a busy actor 46 (212 bytes), the NONE test in a named bool 44; the state after the
// actor with the barrier after both 6. Matched retail callbacks load a parameter in the entry block only when two
// sibling paths use it (0x1b22e0, 0x29f370, 0xa9120).
// Round 125: pointer names reversed 6; split state initialization 6; split actor initialization 6;
// actor declared first 6; outer comparison reversed 6; threshold written > 6 gives 8; memcpy point 6;
// const slot parameter 6; final store before the outer test 52 (189 bytes).
// Round 34 (lane 17, fast): an early return for a busy actor with the barrier 14 (209 bytes); the
// state declared inside the NONE block 6; the flags block's stores 0x41c first 6; flags read into a
// byte before the barrier 38; the busy field in a named long 6. Without the barrier (re-measured) 44.
// Round 169 (lane 4, fast): without the barrier the only change is the 0x26c test loaded into ECX ahead of the
// add (208 bytes), so the slot load is the one cause. The flags test inverted with its arms swapped 38; the slot
// read through its address, then the barrier, then the actor 44; the flags through a seat-selection pointer at
// slot+0x1c formed at the top (0x1ba5c0's view), no barrier, 44; the 0x86 arm with its own final store and
// return 14; the 0x86 test inverted (`< 7` arm first) 22; a 600 s fast annealing permuter run (its reduced
// image scores the original 6): 53 tries, none below 6.
// Round 85 (fast; a compile-only screen reproduces this function exactly): slot used in both successors of the
// NONE test (diagnostic, an extra store in an else) 52 (240 bytes), the load is still not hoisted, unlike
// 0x1b22e0 where the use sits in a join block; the existing seat-selection view for the flags test 6; the point
// copied field by field 33; the flags byte read into a local inside the NONE block 6; the 0x450 store written in
// every arm 6; the early return for a busy actor 14 (repeat). Screened only: an `idle` bool tested in each arm,
// the NONE test repeated in an && chain, flags tested before the NONE test: none loads the slot at entry.
// Round 94 (lane 16, fast): `__assume(state != NULL)` after the state with the barrier 6, without it 44; `__assume(actor
// != NULL)` in place of the barrier 44; the state after the actor with `__assume(state != NULL)` in place of the barrier
// 44; a point pointer at the top with the barrier 6. Diagnostics: a real slot read in the join block after the outer if
// loads the slot in the entry block, but after the 0x26c compare (just before the jne), with or without the barrier
// (retail loads it before the mask); an extra read inside the flags arm does not; an `__assume` at the join does not.
// Round 60 (m3 lane 2, fast): `s_slot_4c *const state` 6; the slot parameter `s_slot *const` 6, without the barrier
// 44; the flags test as `(state->flags & 4) != 0` 6; the point copied through a const reference in the arm 6 (all 6s
// the same code). `register` on the slot parameter does not build (the generated cast rejects it).
// Round 145 (m3 lane 7, fast; a compile-only build of the file reproduces this function exactly): the state as
// `slot ? (s_slot_4c *)slot : NULL` 6; the point through a const reference at the top 6; the flags test as
// `(bool)((state->flags >> 2) & 1)` 6; the body in an inline helper called with (state, actor) and the barrier
// before the call 44 (208 bytes); with (actor, state) parameters and the barrier at the helper's top 6. Compile-only
// diagnostics: a second definition of the state (in an else) loads the slot at entry; a read in the join block
// loads it after the compare; helper forms without the barrier compare in ECX like the body without it.
// Round 172 (m3 lane 6, fast; diagnostics only, reverted: a volatile cast is not keepable): the slot read once through
// a volatile view of the parameter first, without the barrier 50 (210 bytes), with it 29; after the actor lookup
// without the barrier 49 (210), then the barrier 31 (207); the barrier, then the read 29. Each loads the slot in the
// entry block, but the data base then takes ESI (with a `push esi` at entry) where retail keeps it in EDX until the
// constant 4. No untried non-volatile form that touches the slot's load or the entry block is left in this note.
// Round 94 (m3 lane 11, fast): the state as the data block address minus the header size (zero offset through a
// member), no barrier 44 (208 bytes); a reference-typed state, no barrier 44; `__assume` on a slot field at the top,
// no barrier 44, with it 6; the state through a view wrapper with an inline converting constructor 83 (237 bytes),
// with the barrier 80 (234); the outer test inverted with an empty then-arm 6 (same code). Re-measured: data block
// with the actor first and the barrier 31 (207), without 49 (210); state first with the barrier 29. Standalone
// compile-only probes of the same shape: a local aggregate or constructor-built context holding both pointers, a
// derived-type or first-member cast, a dead local store, an empty inline call taking the slot, `__noop`, an empty asm
// block: none loads the parameter before its first use or stops the 0x26c load being formed from base+index ahead of
// the add; only a member at a non-zero offset (the data block) or the barrier does. Readings: retail's 0x26c compare
// stays in memory because ECX already holds the slot and EDX the base when the add is made; the data-block forms
// instead keep the early load and move the base to ESI (pushed at entry), so the cause is a real entry-block use of
// the slot ahead of the compare, not the block pointer.
// Round 240 (m3 lane 3, fast): the parameter typed as the 0x4c slot view in the definition (the table entry cast) 6,
// the same without the barrier 44; the 0x86/0x50c tests nested in an else block 6; the flags arm's point copy before
// the 0x420/0x41c stores 40, its 0x44d store before the copy 14. Diagnostics (reverted): without the barrier, one or
// three more slot reads in the flags arm 44/111, the slot is still loaded after the branch.
// Round 106 (m3 lane 1, fast): the body in a forced-inline helper taking (actor_index, state) 44 (208 bytes), taking
// (state, actor_index) 44, the first with the barrier after its actor lookup 6 (same code). Diagnostics: a flags bool
// computed at the top without the barrier 44 (the flags load is sunk into the NONE block, the slot load with it); a NULL
// test of the state joined to the NONE test 52 (211 bytes: the slot loads in the entry block, the data base moves to ESI).
// Round 185 (m3 lane 6, fast): the busy test repeated in an else-if chain with each arm's test, with/without the barrier
// 52/57 (215/218 bytes); the actor looked up at each use with no actor local, no barrier, 77 (229 bytes); the flags test
// as `(state->flags & 4) == 4` 6 and the busy test as `NONE == actor->unknown26c` 6 (same code). No existing helper
// reads the 0x26c index or writes this arm's fields, so no existing inline call is there to stand in for the barrier.
// Round 125 (m3 lane 16, fast; control 6): without the barrier, a second actor lookup for the NONE block's stores 46 (212
// bytes); the state as a const reference with the barrier 6 (same code); the actor as a reference without the barrier 44
// (208); the busy actor as an early `actor->unknown450 = ...; return;` with the rest unnested, without/with the barrier
// 46/14 (212/209). Matched callbacks with retail's exact entry (the slot loaded between the data-base load and the mask:
// 0x1b4490, 0x1b7860, 0x1c10f0) all use the slot on every path; here it is used only under the 0x26c test.
// Round 253 (m3 lane 3, fast; each without the barrier): the state as `slot ? (s_slot_4c *)slot : NULL` 44
// (208 bytes); the flags test as a bool and a point pointer, both formed at the top, 44; the state
// through a const reference to the slot, declared after the actor, 44; the flags through a const
// reference in the NONE block 44; the actor pointer bound to a const reference 46 (212). Diagnostic
// (reverted): probe stores of 1 and 0 at the top leave the slot load after the branch (48).
// Round 106 (m3 lane 14, fast): the state as a reference to the slot parameter itself, with/without the
// barrier 6/44 (208 bytes); the NONE test in a named bool ahead of the barrier 51 (212); a second barrier
// between the state and the actor lookup 6; the actor as a typed array element of the pool's data 6; the
// state as a reference-bound local (the copy not folded back), with/without the barrier 6/44 (the copy is
// still propagated and the slot loaded after the branch).
// Round 210 (m3 lane 4, fast): a forced-inline accessor returning the slot as the 0x4c state, called before the
// actor lookup or after the barrier 6/6 (same code), without the barrier 44 (208 bytes); a flags byte read after
// the barrier and tested in the NONE block 6 (forwarded to its use), without the barrier 44; the state as the slot's
// data block minus 0xc, no barrier, 44 (folds back to the slot).
// Round 117 (m3 lane 11, fast; a compile-only build of the file still reproduces this function): `switch
// (actor->unknown26c) { case NONE: ... }` for the outer test, no barrier, 44 (208 bytes); an early exit for a NULL state
// ahead of the busy test, no barrier 60 (219 bytes: the slot loads in the entry block, the base moves to ESI and the
// test stays), with the barrier 56 (217); the third parameter read as the type's element (as 0x1ba3f0 does), unused, no
// barrier 44; the slot walked as a byte cursor (`cursor[0x22]`, `cursor += 0x34` before the point copy), no barrier 44,
// with the barrier 6 (same code); the busy test through a `long *` to the 0x26c field, no barrier 44. Screened
// compile-only (each the no-barrier code): `register` on the state, the actor or both; a `goto` to the final store for a
// busy actor; the state defined again in an else arm or under `if (list)`; the slot held in a by-value one-pointer
// aggregate parameter. Diagnostics (reverted): a store of the slot pointer itself into the actor's 0x424 field in the
// entry block gives retail's first eleven instructions exactly (42, 213 bytes, first difference +0x25: the slot loads
// right after the data base, the 0x26c compare stays in memory, the base stays in EDX); a store of it into 0x450, a NULL
// test stored as a bool, or a two-use memory load there keep the load in the entry block but move the base to ESI or
// pull the 0x26c load into EDX. Reading: retail's entry needs a use of the slot pointer's own value in the entry block (a
// dereference sinks to its use); no code-free form of such a use is known.
// Round 144 (m3 lane 12, fast; control 6): the busy field in a named `long target_index`, with/without the barrier 6/44
// (208 bytes); the state formed as a const pointer from the parameter inside the NONE block, with/without the barrier
// 6/44; the point copied through a `point3f const &`, with/without the barrier 6/44; `s_slot_4c const *const state` 6
// (all the 6s are the base's code); the 0x86 test written `> 6` 8.
// M3 lane 15 r101 (fast): the final 0x450 store written first, ahead of the busy test 52 (189 bytes, no tail copies); a
// `point3f const *` to the point formed in the flags arm 6 (same code); the 0x86 arm storing 0x420 before 0x41c 8; no
// barrier with the state declared at the head of the NONE block 44 (208 bytes); no barrier, actor first, the point bound
// to a `const &` at the top and copied from it 44 (208 bytes). Diagnostic (not counted): 1-4 dead initialised locals at
// the top, with the barrier 6 each, without it 44 each, so the slot load is no symbol-count tie. Restored.
// M3 lane 11 r122 (fast, each without the barrier): the actor index cast to a word for the lookup 10 (a movzx load);
// the busy test first with its own 0x450 store and each arm ending in its own store 46 (212 bytes); `(void)list;`
// after the lookup 44; the point copied through a by-value local in the arm 50 (212 bytes); the point flag read into
// a bool ahead of the actor lookup 44. Compile-only (same code as the no-barrier body): a const reference to the
// point at the top, the state NULL test joined to the busy test, the busy field in a long, the flags bool at the
// top, a point pointer at the top; flags /G6, /Ob2, /Oi-, /Ot leave the slot load after the branch.
// M3 lane 15 r108 (fast with 0x1ba3f0/0x1ba990, both MATCH; control 6): the busy test as an empty first arm of one flat
// else-if chain, with the barrier, 6 (same code); the flags arm's point copied through a `point3f *` to the actor's
// destination point, with the barrier, 9; the body as a forced-inline member function of a view derived from the 0x4c
// state, called on the slot, with/without the barrier at its top 6/44 (208 B); the busy field in a `long` read right after
// the actor lookup, then the state, then the barrier, 49 (210 B). Compile-only diagnostics (not counted): a second
// definition of the state (a NULL fallback) after or before the actor lookup puts the slot load in the entry block but
// moves the data base to ESI; a real slot read after the outer if, with or without the barrier, loads the slot just
// before the jne (after the compare: an allocator load is not hoisted); `#pragma optimize` g off, s on, y off are all
// further off. Retail's entry needs the state as a real, unpropagated definition made after the data-base load.
// M3 lane 16 r148 (fast with 0x1ba3f0/0x1ba5c0, both MATCH each time; control 6): the flags byte bound to a `byte const &`
// at the top, without/with the barrier 44 (208 B)/6 (same code); a discarded `(void)state->flags;` read at the top, no
// barrier, 44 (removed); the point copied through a block-local `point3f` in the flags arm, no barrier, 50 (212 B). The
// slot load still sinks to the NONE block in each.
// M3 lane 12 r154 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, each with the barrier): the state assigned again from
// the slot at the head of the NONE block 6; the NONE test in a bool read through a `bool const &` 50 (212 B); a second pointer
// to the slot for the point copy 6; the 0x86/0x50c arms' 0x41c/0x420 stores through a forced-inline setter 6; the busy field
// bound to a `long const &` for the NONE test 6 (all the 6s the same code: the slot still loads after the jne).
// M3 lane 3 r276 (fast with 0x1bca20, 0x1ba3f0, 0x1ba5c0, all MATCH; control 6): the 0x50c arm as a call to the existing
// callback 0x1bca20 (its body is that arm) 58 (192 B, the call stays out of line), with `inline` on its definition 58
// (still a call), with `__forceinline` on its definition 46 (211 B: inlined, but the barrier makes it look the actor up
// again), the same without the barrier 46 (212 B, the no-barrier entry). Compile-only screen (same code as the barrier
// body or the no-barrier body): the state as `&slot->type` cast, with/without the barrier; the state declared after the
// actor ahead of the barrier; `&((s_slot_4c *)slot)[0]` without the barrier; the flags test through a const cast of the
// slot without the barrier.
// M3 lane 7 r199 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state typed as a tail view of the slot's
// data block (`(tail *)slot->unknownc`, offsets 0xc lower), declared after the actor with the barrier 31 (207 B), before
// the actor with the barrier 29, with the actor as a typed array element of the pool's data and the barrier 31; that
// tail view used for the flags test only (the point still through the state) with the barrier 6 (same code); a
// `byte const *` to the flags byte formed from the data block after the actor, with the barrier 6. Compile-only (exact
// here): a tail view used once is folded and sunk like the plain cast; a zero offset added through an `long` local, and
// the data block minus the header size, fold back to the plain cast (44 code without the barrier). Reading: only a
// pointer variable with two uses and a non-copy definition is anchored where it is defined; the data block anchors the
// slot load at entry (retail's schedule) but its +0xc temporary holds EDX at allocation, so the data base goes to ESI.
// M3 lane 16 r156 (fast, control 6): reads of the slot parameter through its own address after the actor lookup:
// volatile, then the barrier after the lookup and a second barrier after the read 28 (205 B); volatile after `actor, barrier`
// 29; the state declared bare first and assigned by a volatile read after the lookup, no barrier, 49 (210 B); a plain read
// through a `s_slot *const *` to the parameter between two barriers 6, and after the lookup ahead of the barrier 6 (both
// the base code: the barrier does not pin a parameter read). Reading: each volatile form loads the slot in the entry
// block (after the data base as retail when the read follows the lookup), but ESI's save then moves to the entry and the
// data base folds into the add or takes ESI; retail keeps the ESI save in the flags arm (shrink-wrapped) and the data base
// in EDX. Re-measured: volatile read first, without/with the barrier 50/29; after the lookup, then the barrier 31.
// M3 lane 16 r163 (fast, control 6): the barrier at the top of the body, ahead of the state and the lookup, 44 (208 B);
// no barrier at the top and one at the head of the NONE block 43 (208 B); no barrier with the busy field bound to a
// `long const &` for the test 44 (208 B); the state declared after the barrier 6 (same code); the slot's data block typed
// through `slot->unknownc` (the slot-data-block form) declared first, no barrier, 50 (210 B). Diagnostic (reverted): an
// empty `if (actor->unknown26c == NONE && state) ;` after the barrier folds (6, same code).
// M3 lane 4 r237 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the flags byte read into a local after the actor
// lookup, ahead of the barrier, and tested in the NONE block 38 (205 B, first +0x1e: the entry is then retail's through the
// add, the slot loaded into ECX between the data base and the mask, but the flags byte loads in the entry block into DL where
// retail reads it into BL inside the NONE block); the same flags local declared first 45; actor, state, flags local, barrier
// 38; a second actor lookup for the NONE test with the barrier 53 (212 B); the barrier moved ahead of the final 0x450 store 51
// (190 B). Reading: a read through the slot pinned in the entry block gives retail's entry schedule exactly; retail's own
// entry load has no such read.
// M3 lane 7 r201 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6; each without the barrier): the state through an
// inline helper returning a one-pointer aggregate by value, declared after or before the actor, 44/44 (208 B: folded, no
// block boundary); the NONE block as `while (...) { ...; break; }` 44 (same code); as a loop on a flag set at its end,
// `while (!done && ...)` or `while (... && !done)`, 44/44 (the back edge is folded before any hoisting). Diagnostics
// (reverted, not keepable): the NONE block as a one-pass counted loop, `for (pass = 0; pass < 1 && ...; pass++)` or with
// the busy test as a `break` inside, 75 (230 B) each, and `for (bool pending = true; pending && ...; pending = false)` 79
// (229 B): the loop stays, but its invariant slot load is hoisted into the entry block exactly where retail has it (the
// first six instructions are retail's: slot into ECX right after the data base, then the mask, the multiply and the add
// ahead of a memory compare), so retail's entry is what a hoisted load ahead of a block boundary gives; an unreachable
// call taking the slot parameter's address (the parameter then lives in memory and the state copy is pinned where it is
// written), state first 50 (210 B), actor first 49 (210 B): the load is in the entry block but the data base moves to ESI
// and the 0x26c value to EDX, as the volatile forms. Reading: retail needs both the load in the entry block and a block
// boundary between the actor's add and the 0x26c compare; a real statement there or a loop preheader gives both, a
// pinned copy alone does not. No loop spelling found that is removed after the hoist.
// M3 lane 6 r220 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the compiler's write-only barrier in place of the
// read/write barrier 6 (same code: the slot load still sinks, so the barrier is not what holds it below the branch); the busy
// test through a file-local inline `actor->unknown26c == NONE` predicate, no barrier, 44 (208 B), with the barrier inside the
// predicate 6 (same code); the state taken after the actor lookup by a 4-byte memcpy of the parameter, no barrier, 44; the
// state as a pointer-to-integer round trip after the lookup, no barrier, 44. Compile-only (exact here, each the barrier or
// no-barrier code): a label ahead of the busy test, the busy test inside `do ... while (0)`, an inline getter returning the
// 0x26c field, a result-style inline predicate, the barrier inside an inline lookup helper, the state defined or assigned
// again after the barrier. Diagnostics: a NULL test of the state after the lookup loads the slot before the compare but
// moves the data base to ESI; a slot read in the join block loads it after the compare.
// M3 lane 15 r127 (h2m fast; control 6): the state picked by the busy test (`state = actor->unknown26c == NONE ? slot :
// NULL`, then `if (state)`) 57 (215 B, a branchless select); the slot parameter typed `long` (table entry cast) 6; the
// third parameter typed `long` 6; `__assume(state != NULL)` with a redundant `state &&` in the busy test 6 (the guard goes
// before allocation); the flags test through the slot's own data member (`slot->unknownc[0x22 - 0xc] & 4`) 6 (all the
// 6s the same code).
// M3 lane 1 r145 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6; a compile-only build of the file is exact
// here): the slot's 0x1c seat-selection view (0x1ba5c0's) used for both the flags test and the point copy, formed at the
// top with the barrier 29 (the pool pointer takes EDX, the data base folds into the add, ESI pushed at entry); formed
// after the actor lookup and the barrier 31 (207 B: the slot loads after the data base as retail, the data base takes
// ESI); formed between the lookup and the barrier 31 (same code); formed at the head of the NONE block 6 (same code); a
// one-use point or flags pointer formed after the lookup, before or after the barrier, 6 each (same code: it sinks).
// Reading: a two-use pointer at a non-zero offset anchors the slot load in the entry block, but its offset temporary
// holds a scratch register at allocation, so the data base goes to ESI.
// M3 lane 16 r170 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state as a platform typedef declared at
// the head of the NONE block, with the barrier, 6 (same code); the flags arm's point copy through a `point3f *` to the actor's
// destination 9; no barrier with the busy test written `actor->unknown26c + 1 == 0` 42 (205 B: `mov edx, [eax+0x26c]; inc
// edx`, the slot still loads after the branch); no barrier, actor first, the busy test with both sides cast to `dword` 44
// (208 B); the NONE test joined with `&& state`, with the barrier, 47 (209 B).
// M3 lane 7 r212 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state converted through a two-member
// shared-storage local after the lookup 6; the state as the address of the slot's first member (zero offset, two uses) after the
// lookup 6; retail's entry order spelled out (the pool's data named, the state cast, then the actor arithmetic, then the
// barrier) 6; that order with the slot's data block as a two-use tail view in place of the cast 29 (205 B: the slot loads
// right after the pool pointer as retail, but the pool pointer takes EDX, the data base folds into the add and ESI's
// push moves to the entry); that order with a second state copy for the point 6; the flags test through a file-local
// inline predicate taking the state by const reference 6. Diagnostics (reverted at once): the volatile read after the
// lookup with the barrier 31, the same with the 0x420 store changed to 5 (no shared 4 in EDX) 44 with the data base
// still in ESI, so ESI is not taken because of the shared constant: an anchored slot value overlaps the data base.
// M3 lane 14 r143 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): a dead early copy of the 0x450 store after
// the barrier, the final store kept, 33 (205 B: the early store is not eliminated and takes EDX for its constant); the
// same with no barrier 40; the early store between the lookup and the barrier 33; the 0x450 store also at the head of
// the NONE block 42 (211 B); the state declared NULL and assigned from the slot after the lookup 6 (same code).
// M3 lane 3 r296 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the busy test as a guard (`if (busy !=
// NONE) { 0x450 store; return; }`) with the barrier 14 (209 B), without it 46 (212 B); the busy test as a one-case switch
// (`case NONE:` ... `break;`) with the barrier 6 (same code), without it 44 (208 B); the state as a `s_slot_4c *const &`
// bound to the parameter (a reinterpreting reference), ahead of or after the actor, 6/6 (same code).
// M3 lane 4 r249 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, each with the barrier): the state read through a
// `s_slot *const *` to the parameter as the first statement 6; the 0x86 test as `!(... < 7)` 6; actor first, then the state,
// then the barrier and `(void)list;` 6; the busy test as `!(... != NONE)` 6; the flags test through a cast of the slot
// parameter at the test 6 (all the same code: the slot still loads after the jne). Without the barrier re-measured 44 (208 B).
// M3 lane 1 r157 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH each time; control 6, no barrier 44 at 208 B). By-value
// copies (an inline accessor returning a small aggregate by value, the form that matched 0x151b80), each without the
// barrier: the state through a one-pointer aggregate copied from the parameter's own home, declared first or after the
// actor, 44/44 (folded); the vehicle index through a one-long aggregate accessor in the test 44 (same code), named at the
// top ahead of the state 44; the flags byte through a one-byte aggregate accessor in the arm 39 (205 B: `mov dl, [ecx +
// 0x22]; test dl, 4`, the constant 4 no longer shared, the slot still loads after the jne); that copy named at the top
// after the actor 38 (205 B, first +0x1e: retail's first seven instructions exactly with no barrier, the slot into ECX
// after the data base and the 0x26c compare in memory, but the byte loads in the entry block into DL and ESI is pushed
// there), named ahead of the actor 50 (210 B), with the barrier after it 38 (same code as without); the copy at the top
// unused with the plain test in the arm 44/44 (dropped early, named or discarded); the copy joined to the busy test as
// an always-true term 44; actor and state through a two-pointer aggregate returned by value from an inline routine 49
// (210 B: the slot loads in the entry block after the 0x26c load, the data base in ESI), filled through an out-pointer
// 44; the state through a one-pointer aggregate built from the parameter and returned by value 44; the seat group
// (0x1c..0x23) copied by value at the top and its flags tested 86 (237 B, a real stack copy), through an accessor 86,
// the four bytes from 0x20 60 (218 B), the 0x14-byte seat selection 116 (260 B). Diagnostics (reverted): a self-copy
// `state->flags = state->flags;` at the top 38 (the store goes, the load stays in the entry block and feeds the arm's
// test: the 38 code), `state->flags |= 0;` 38; self-copies of another byte, of the 0x1c dword, of the header or of the
// point 44 each (dropped early). Reading: a statement that reads through the state between the actor lookup and the
// busy test gives retail's entry and memory compare with no barrier, but every such read tried leaves its own load in
// the entry block; retail's entry statement leaves only the slot load.
// M3 lane 13 r145 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state converted through `(void *)` 6;
// the actor as an `s_actor_view &` with the barrier 6; the busy test held in a named bool after the barrier 6 (all three
// the same code); a second barrier at the head of the NONE block 7; a second barrier ahead of the state and the lookup
// 6 (same code).
// M3 lane 12 r179 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the flags tested through a bool set ahead of
// the barrier, `bool point_target = (state->flags & 4) != 0;` 38 (208 B: the test and `setne` in the entry block); the
// flags as a `long` local read ahead of the barrier 37 (205 B, first +0x1e: retail's entry through the add, the slot into
// ECX right after the data base, but the flags `movzx` into EDX in the entry block and ESI pushed there); that local read
// first, ahead of the actor lookup, 44 (first +0x5); read after the barrier 6 (same code: it sinks); actor, `long` flags
// local, no barrier, 44 (208 B). A read through the slot anchored by the barrier always brings its own load into the
// entry block; retail's entry has the slot load alone.
// M3 lane 13 r150 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6; each without the barrier): the actor assigned in
// the busy test's condition 44 (208 B); the busy test as an empty first arm of one flat else-if chain 44; a second state
// pointer for the point copy 44; the state assigned again from the slot at the head of the NONE block 44 (all the no-barrier
// code). Matched functions found by a scan for a stack parameter loaded in the entry block and read after its branch
// (0x1b22e0, 0x25fe50, 0x227600) read it on both paths or after the join; matched 0x1c14b0 (actor test, then a slot test)
// loads the slot after the branch, as ours does here.
// M3 lane 15 r140 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6; aimed at keeping the state from being
// copy-propagated into the slot): the state started NULL, then assigned from the slot ahead of the actor lookup 6; started
// NULL and assigned after the lookup, then the barrier 6, the same without the barrier 44 (208 B); started NULL and
// assigned after the barrier 6; declared bare and assigned after the lookup 6 (the 6s the same code: the dead first store
// is removed before the copy is propagated). Matched functions that load a stack parameter in the entry block and read it
// only on the fall-through path (0xa8dd0, 0xc40f0, 0x195820) use it in two sibling arms or through its address.
// M3 lane 6 r238 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Reading from the allocator's side: the slot
// is a register candidate over the NONE block and the flags arm only, and its load from the parameter home is placed in
// front of its first use, which is after the branch; retail's load sits in the entry block after the pool and data loads
// (it takes ECX once the pool pointer is dead and is scheduled ahead of the mask), so retail's slot is defined in the
// entry block after the actor lookup, and with ECX and EDX both held there the 0x26c compare stays on memory without a
// barrier. Diagnostic (a volatile read of the parameter after the lookup, with the barrier; never in the tree): 31, and
// no single forced register or schedule choice on it gives retail's code, so that anchored read is not retail's shape
// either. No barrier: the state set NULL in an else arm of the busy test 44 (208 B); the state started NULL and assigned
// from the slot at the head of the NONE block 44; the busy field in a named long read after the state 44; the actor
// looked up through a `long const &` to the index parameter 44; the slot read through a `s_slot *const &` to the
// parameter 44; the state read through a `s_slot_4c *const &` to the state local 44. With the barrier: the actor looked up
// through a `long const &` to the index parameter 6 (same code).
// M3 lane 13 r155 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, no barrier 44 at 208 B): the flags test as a
// one-bit bit-field member of a view of the slot (`byte point_target : 1` at 0x22), with the barrier 6 (same code),
// without it 44, without it and the actor first 44; no barrier with the state through a file-local inline accessor
// taking the slot by reference (`slot_view_4c(*slot)`) 44; no barrier with the pool's data named, then the state, then
// the actor as `&actors[index & 0xffff]` 44; no barrier with the state read out of a two-pointer shared-storage local
// declared after the actor 44 (all the no-barrier code); the final 0x450 store through its own `actor_get(actor_index)`
// lookup, without/with the barrier 77 (229 B) / 71 (226 B): the lookup after the arms' stores is not merged with the
// first. Allocator search on the no-barrier body (24 forced register picks and rankings): none changes the entry, the
// slot is no candidate in the entry block at all, so the load's place is decided before allocation.
// M3 lane 13 r157 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): allocator view: the slot is a register value
// over the NONE block and the flags arm only, so its load is placed before allocation; 40 forced scheduling choices in the
// entry block give 6 each. No barrier: `(void)slot;` after the lookup 44 (208 B), `(void)list;` 44; the flags and point
// through a view of the slot's data block formed first 50 (210 B: the slot then loads in the entry block into ECX, but the
// pool pointer takes EDX, the data base ESI and the 0x26c load is hoisted into EDX ahead of the add), formed after the
// lookup 49 (210 B), between a named pool data read and the written-out lookup 50.
// M3 lane 7 r229 (fast with 0x1ba3f0/0x1ba5c0, both MATCH each time; control 6). The allocator gives the slot
// one piece over the NONE block only (its load sits where the block starts), and a forced-ranking search over 300
// single scheduling decisions finds no match, so the entry-block load is decided before scheduling. Forms (each read
// after the barrier, tested in the NONE block): the flags byte in a local 6; that with a `point3f const *` to the point
// for the copy 6; the flags in a `long` 6; the test held in a bool 6 (all four the same code: the read sinks into the
// NONE block with the slot load); the flags byte local with no barrier 44 (208 B).
// M3 lane 2 r152 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), each without the barrier: `__assume(slot !=
// NULL)` as the first statement 44; the state as `slot ? (s_slot_4c *)slot : NULL` 44; the flags test held in a bool
// inside the NONE block 44; the point bound by `point3f const &` at the top for the copy 44; the state declared inside
// the NONE block 44 (all the no-barrier code, 208 B). The listed data-block form (FORMS-slot-data-block) does not fit:
// retail reads +0x22 and adds 0x34 to the slot itself.
// M3 lane 5 r249 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, each with the barrier): the point copied as
// the actor's whole target aggregate (`*(u_actor_target const *)&state->point`) 6 (same code); the point through the existing
// three-real point setter 42 (213 B); the second parameter typed as the state itself (no cast local, the table entry cast)
// 6 (same code); the point copied ahead of the 0x420/0x41c stores 40 (207 B); the busy field read into a named long
// between the lookup and the barrier, tested after it, 49 (210 B).
// M3 lane 14 r161 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): no barrier, the pool pointer named first,
// then the state, then the actor from the pool's data 44 (208 B); no barrier, the flags test written `!= 0` 44; no
// barrier, the flags byte bound to a `byte const &` after the actor and state 44; the actor as the pool's data plus a
// `(word)` index, no barrier 10 (205 B: `movzx` index load, register compare of 0x26c), with the barrier 48.
// M3 lane 2 r159 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the masked index named first (`long
// absolute_index = actor_index & 0xffff;`) and the lookup written out on it, no barrier 44 (208 B), with the barrier 6
// (same code); the NONE block's reads and stores through an `s_actor_view &` bound at its head, no barrier 44; the 0x86
// and 0x50c tests nested in an else block, no barrier 44; the actor set to the pool's data and then advanced by the
// masked index (two definitions), no barrier 44. Scheduler view (diagnostic): without the barrier the 0x26c load is
// formed from the index and the data base and scheduled ahead of the add, so it is not folded into the compare; the
// barrier keeps it after the add, where the compare folds it, but the slot stays a candidate of the NONE block and its
// flags arm only, so its load is placed in the NONE block.
// M3 lane 8 r247 (fast reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6; parameter-read diagnostics,
// each reverted at once, with the barrier unless stated): the state from a volatile read of the slot parameter at the
// top 29 (the slot loads first, the pool goes to EDX and the data load folds into the add); after the lookup, before
// the barrier 31 (207 B, ESI pushed in the entry block); after the barrier 29 (the slot load lands after the compare);
// the pool's data named first, then the volatile slot read, then the lookup written out 29 (the named data is
// substituted at its use, after the read, and folds), the same without the barrier 50 (210 B); the slot read once
// through a `s_slot *const *` to the parameter at the top 6 (same code: the indirection folds).
// M3 lane 5 r257 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, no barrier 44 at 208 B): the state bound as
// `s_slot_4c &state = *(s_slot_4c *)slot;` (`state.` at each use) 44, with the barrier 6 (same code); the actor bound as
// `s_actor_view &actor = *actor_get(actor_index);` with no barrier 44; the flags test written `(flags & 4) == 4` with no
// barrier 44; the actor looked up first and the state after it with no barrier 44 (listed above at 41, re-measured);
// the slot read once through a `s_slot *const *` to the parameter with no barrier 44. Allocator view on main: the slot is
// one candidate over the NONE block and the flags arm only (B2..B3), so its load is placed at B2's head; retail's
// load sits in the entry block, as if a copy of the slot made there survived to allocation and was then coalesced.
// M3 lane 15 r158 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the point copied by a 12-byte memcpy, with
// the barrier 6 (same code), without it 44 (208 B); one flat chain with the busy test inverted first and each path ending
// in its own 0x450 store, with the barrier, 45 (208 B); the body as a `__forceinline` routine taking (actor, state), called
// with the lookup and the cast as arguments, no barrier, 44; the same taking (state, actor) 44. Diagnostics (semantics
// changed or a parameter reused, reverted at once): the NONE block's head made a loop join by a goto from the 0x50c arm
// 49 (212 B: the slot loads at the head of the NONE block, ahead of the join, so a multi-predecessor head does not move
// the load into the entry block); the slot parameter reassigned to the point's address in the flags arm 6 (same code).
// Allocator view: the slot is one candidate over B2..B3; any candidate that covers B1 conflicts with B1's pool and data
// temporaries at block granularity, which is why every anchored form sends the data base to ESI.
// M3 lane 12 r202 (h2m fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the flags read through a seat-selection
// pointer at +0x1c (0x1ba5c0's view) declared at the top 6 (folds, same code), without the barrier 44; the point's
// address named at the top and copied through it 6; the state cast declared after the lookup and the barrier 6 (same
// code); the barrier moved ahead of the lookup 44 (208 B). A forced-ranking search over 30 scheduler decisions finds no
// match: the slot's load is not in the entry block's region at all. All restored.
// M3 lane 14 r171 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), each with the barrier: an empty
// `do {} while (false);` join marker as the busy test's else arm 14 (209 B: the tail stores are laid out again, the slot
// still loads after the compare), as the else arm of the NONE block's chain 14 (209 B), right after the barrier 6, between
// the lookup and the barrier 6, at the end of the flags arm 6 (same code). All restored.
// M3 lane 11 r184 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH; control 6; barrier kept): the flags test as
// `(state->flags & 4) != 0` 6; the state cast after the barrier with the flags byte read into a `byte` there 6; the
// point copied through a `point3f const &` 6; the busy test as `!(actor->unknown26c != NONE)` 6; no state local, the
// slot cast at each use 6 (all the same code). Body unchanged.
// M3 lane 8 r255 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH; control 6; barrier kept): a forced-ranking
// search over 40 scheduler decisions finds no match (the slot's load is not in the entry region). Forms: the flags'
// bit 2 as a one-bit field overlaying the flags byte, tested directly 6, through TEST_FIELD_BIT 6; the state cast
// after the actor lookup 6; the actor pointer const 6; the state cast at the NONE block's top 6 (all the same code).
// Body unchanged.
// M3 lane 13 r176 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH; control 6, no barrier 44 at 208 B; each without
// the barrier): the state kept in the third parameter's variable (assigned from the slot, read through a cast) 44; the
// slot copied into the third parameter and back ahead of the state cast 44; the slot parameter cleared after the point
// copy (a later store to the parameter) 44 (the three the no-barrier code: the copies are propagated and the dead store
// dropped); the state picked by a ternary on the busy test and tested as a pointer 62 (218 B); the busy test joined to
// the flags test with the other two arms under a second busy test 41 (209 B: the 0x26c value loads into ECX and the
// data base moves to ESI). Body unchanged.
// M3 lane 3 r330 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH; control 6): the arms as a `do { if (busy)
// break; ...; break; } while (false)` with the barrier 14 (209 B), without it 46 (212 B); with the barrier, the state
// through an integer round trip of the slot 6 and a const reference to the state declared after the barrier 6 (same
// code); the flags arm's point copied ahead of its 0x420/0x41c stores 40 (207 B); no barrier, actor first, the busy
// field in a named long and the slot joined to the busy test 50 (212 B). Body unchanged.
// M3 lane 14 r177 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH; control 6): the pool's data read into a named
// pointer ahead of the barrier, the state cast and the actor arithmetic after it 10 (205 B, first +0x0: pool and data
// load ahead of the index; with no barrier after the add the 0x26c compare still stays in memory); that form with the
// state cast ahead of the barrier 10, with the masked index named too 10; the slot read once through a `s_slot *const *`
// to the parameter after the lookup and the barrier 6 (same code), formed at the top with no barrier 44. Diagnostics
// (reverted at once): a volatile read of the slot between the lookup and the barrier 31 (207 B) loads the slot after the
// data base as retail and keeps the memory compare, but the allocator's last pass (a free register for each memory
// operand of an arithmetic instruction, the block walked backward from its end with a rotating start) gives the
// compare's operand EDX while the slot holds ECX, so the add's data operand gets ESI; on this body the compare's operand
// takes ECX and the data base EDX. A slot read after the join loads it at the end of the entry block, after the compare,
// in every form tried (with/without the barrier 68/75, on the split form 70), so retail's load is not a hoisted one.
// A shared validity destination through the slot data block or whole slot scored 44/32. Publishing
// mode and validity together by pointer or member pointer scored 49/52. Selecting active paths first
// or the inactive fallback first scored 51/51, the latter with a data-block lookup 50. Dispatching
// by validity destination scored 44, or 52 with the data block. The whole-slot load still follows the gate.
// Using the masked slot bit as the installed target kind scored 41 through the data block and 42
// through the whole slot. An unavailable kind for a busy actor scored 49/42 (whole/data), distinct
// positive, zero and unavailable paths 31/39. A common decoded-kind store scored 56/66. Returning
// early on the unavailable kind scored 55. The data-block form loads the slot early into EDX.
// Selecting a mode, kind and optional point as one request scored 62 from the slot data block,
// 58 from the whole slot, or 57 with the actor fallback selected first. Returning the request
// by value scored 96, fallback first 91, data block 100, ordinary actor lookup 100. Selecting
// the fallback mode or kind before the point scored 51 each, mode through the data block 52.
// The fallback selectors retain the 205-byte length but change the actor tests.
// M3 lane 6 r271 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the slot parameter typed `void *` (table entry
// cast), with/without the barrier 6 (same code)/44; the slot's data block as a two-use tail view with the pool's data
// bound to a `byte *const &`, barrier, 29; the pool's data named, then the barrier, then the tail view and the actor
// arithmetic 18 (205 B: the slot loads in the entry block with no ESI push, retail's shape, but the pool and data load
// ahead of the index into EAX/ECX, the slot takes EDX and the constant 4 ECX); the index named first in that form 18;
// data, actor, tail view, barrier 31 (207 B: slot and pool both ECX as retail, the data base ESI); data, tail, actor,
// barrier 29; data, barrier, actor, tail, barrier 8 (the slot loads after the add); a `do {} while (false);` marker
// after the lookup with the plain cast or the tail view, no barrier, 44/49/50; the NONE block in a one-trip counted
// loop 44 (removed before any hoist). Allocator view of the 31 form: the tail view's +0xc temporary holds EDX when the
// data base is given its register, though it is folded later, so the base takes ESI; a forced-ranking search over 24
// decisions finds no match.
// Rank-specific slot-kind selection through the payload or whole slot scored 85/109.
// Splitting on fallback availability scored 101/100, splitting off point-only actors 102/126.
// Joining the point after rank-specific fallback stores scored 65/63. An ordinary actor
// lookup with the payload scored 95 for rank-specific kinds and 75 for the joined point.
// The slot still misses the entry load before the actor-index mask.
// M3 lane 1 r196 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the definition `static` (reached only through
// the handler table) 6 (same code); no barrier with `s_actor_view *const actor` first and a `s_slot_4c const *const`
// state after it 44 (208 B); with the barrier, the flags arm last behind a negated flags test 38 (209 B); no barrier,
// actor and state declared bare and assigned in order 44 (208 B); the busy test as `NONE == actor->unknown26c` 6, the
// flags test as `(state->flags & 4) == 4` with the barrier 6 (both the same code). Body unchanged.
// The slot still loads after the actor test. A target record for mode, kind and value scored 17
// with the whole slot, 37 with the payload. A record for kind and value alone scored 17/37.
// Selecting the writable record by actor eligibility scored 56/56, or 42/43 for kind and value.
// The flags or point address as the eligible input scored 41 each, the payload address 48.
// A typed payload nested in the slot scored 6 with direct members, 29 through its address,
// 48 with its address selected by eligibility. Preserving null for either payload view scored 60.
// The whole flags byte or NONE scored 43/41 (whole slot/payload). Testing its point bit before
// an out-of-range sentinel scored 54, or 53 with actor eligibility kept separately.
// M3 lane 14 r190 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the slot parameter typed as a reference
// (`s_slot &`, the table entry cast, the state from its address) with/without the barrier 6/44 (208 B); the parameter
// as an `s_slot_4c &` used directly with no state local, with/without the barrier 6/44 (the 6s the same code);
// `__restrict` on the state or the actor does not build with this compiler; the read-only barrier is no intrinsic
// here (an out-of-line call, 48, 210 B). Body unchanged.
// Returning the slot with the full occupancy handle scored 40 at 207 bytes with or without the lookup
// barrier. The slot loads into ECX before the index mask. The only aligned instruction difference is a
// separate load of the occupancy field into EDX followed by a register comparison (held as a patch).
// Whole slot/payload scores for the two field addresses were 41/41 at entry, 38/44 returned after lookup,
// 42/43 filled on admission and 52/61 for an empty pair on a busy actor. Returning the actor through an
// output scored 44/50. Returning the updated actor from separate field addresses or their pair scored
// 216/215.
// Returning the source with just the point address scored 43/43, with just the flag address 38/43.
// Returning eligibility with the optional point as output scored 39/25, reversing the outputs 58/58.
// Pairing the source with the eligibility value, occupancy handle or field address scored 84/89, 40/44 and
// 43/48.
// Returning the handle after the barrier scored 44. Returning the field address after it or with an
// ordinary lookup scored 54/43. Directly initializing the slot and handle before, after or without the
// barrier scored 49/6/44.
// With an ordinary lookup then with the barrier, returning the whole owner and slot scored 50/29. Testing
// the returned handle immediately scored 40/40. Returning the slot with the handle as output scored 44/49,
// reversing the outputs 44/49. An enumerated admission status scored 47/47, a borrowed occupancy field
// 43/43.
// A read-only owner returned with the slot for the gate alone scored 49/31 with an ordinary lookup or the
// barrier, for all three predicates 49/31. Returning the occupancy value or its field address before the
// slot scored 44/47.
// Using a typed payload on the declared slot itself scored 6/29 through direct members or a payload
// pointer, 44/50 without the barrier. The native slot returned with the occupancy handle scored 40/40
// without or with the barrier.
// Deferring both actor fallbacks, just the low fallback, or its already-eligible receiver
// scored 36 through the slot payload and 14 through the whole slot in each case. Carrying
// the eligibility field instead scored 41/20. An ordinary actor lookup scored 46 for both
// fallbacks or the low fallback alone. Publishing the common command before the deferred
// receiver's test scored 56/59 (payload/whole slot), or 56/58 with eligibility decided first.
// The payload hoisted the slot before the index mask but also saved ESI ahead of the gate.
// M3 lane 14 r195 (fast with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the flags arm's point copied through a
// `u_actor_target *` to the actor's 0x424 target formed in the arm 9; actor, state, then a `point3f const *` to the
// slot's point ahead of the barrier 6; the state as a const reference bound to the slot after the barrier, used through
// its address 6; the vehicle index read into a named long after the actor and state, ahead of the barrier 49 (210 B);
// a `byte const *` view of the slot ahead of the barrier with the state cast from it at the head of the busy block 6
// (the 6s the same code). Body unchanged.
// Returning the unresolved actor handle with the slot payload or whole slot scored 50/29,
// or 55/50 with an ordinary lookup. Forming either slot view after the lookup scored 29.
// Pairing the handle with the flag and point addresses scored 43 for both views, or 50
// without the barrier. Returning the actor from target installation scored 218/221.
// Carrying the selected source past both fallbacks scored 38/41 (whole slot/payload),
// or 41/42 when only the point copy was deferred. Pairing the pool with the slot scored
// 30/52, or 33/49 with the handle included. The whole-slot forms loaded the slot early
// but folded the pool-data read into the actor address addition.
// M3 lane 14 r197 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), each without the barrier, aimed at a
// loop around the busy test that is removed only after the slot's load is placed (re-measured: the one-pass counted
// loop `for (pass = 0; pass < 1 && busy == NONE; pass++)` 75 at 230 B, its first six instructions are retail's;
// `for (bool pending = true; pending && busy == NONE; pending = false)` folds, 44). `for (;;) { if (busy == NONE)
// { arms } break; }` with a back edge under a repeated test of a value just tested: `else if (actor->unknown50c)
// continue;` after the 0x50c arm 46 (205 B: the loop is folded early, the slot loads after the jne and the 0x86 and
// 0x50c arms are laid out ahead of the flags arm), `else if (actor->unknown086 >= 7) continue;` after the 0x86 arm 44
// (208 B), `else if (state->flags & 4) continue;` after the flags arm 44, `else if (busy == NONE) continue;` as the
// busy test's else 44; `while (busy == NONE)` with a `break` at each arm's end and `if (!actor->unknown50c) break;`
// ahead of the 0x50c arm 44. A repeated test is folded before the loop is seen, so none keeps a loop head ahead of
// the compare. Body unchanged.
// Returning the actor storage base with the payload/whole slot scored 50/46, or 53/46 without the barrier.
// Direct initialization scored 18/10. Advancing the typed storage cursor before returning it scored 47/5.
// The whole-slot form at 5 is held as a patch: the slot and memory compare are in place, but EDX holds
// the handle and EAX the pool and data. Returning storage with a slot output scored 29/6 for payload/whole,
// returning the slot with a storage output 29/6. Returning the whole slot first scored 46/46 with/without
// the barrier, returning the payload first 50 with it. Capturing handle, storage and slot scored 15/44
// for whole/payload, 15 for whole without the barrier. An absolute ordinal scored 15/44, a byte offset
// 52/54. Returning the ordinal or offset with a whole slot/payload, then resolving against live storage,
// scored 29/50 or 45/49. Whole slot first with ordinal/offset scored 29/45, or 50/45 without the barrier.
// Resolving the actor with its accessor inside a returned pair, direct initializer or constructor scored
// 31/6/17, or 49/46 for the return/constructor without the barrier. Resolving by byte cursor or computed
// offset scored 31/31, or 49/49 without the barrier. Capturing handle, whole slot and storage in callback
// order scored 2/10 returned/direct, or 2/7 when capturing the absolute ordinal.
// Reading the pool or storage before the returned capture scored 2/2. Filling handle, storage and slot
// scored 15/10 returned/direct. Supplying the storage or the pool to the capture scored 2/2.
// Reading pool/storage before direct capture scored 10/10. Keeping the pool after the arguments and
// using the typed datum lookup scored 29/6 returned/direct. The score-2 form is held as a patch.
// NOT kept: one-caller helper and order. The only difference is the pool pointer in EDX, retail ECX.
// With the pool's backing-storage member borrowed until lookup, payload/whole slot scored
// 54/32 returned, 29/6 directly initialized, 59/55 with lookup after the barrier and 58/54
// without it. A separate pool-bound actor handle scored 33/6, returned with the slot
// 49/33, directly initialized with it 33/6. Capturing the backing array after the handle
// and slot without the barrier scored 46/2. Consuming the borrowed storage member at
// capture scored 2/2 for the whole slot with/without the barrier, 45 for the payload.
// Consuming a pool reference at capture scored 2/2 for the whole slot. Binding the handle
// and whole slot before adding the array scored 2/2 by value with/without the barrier,
// 2/2 by reference, or 45 by value with the payload and barrier. The barrier-free
// two-difference form still reads the pool into EDX. NOT kept: one-caller helper and order.
// M3 lane 15 r191 (fast screens, single address; control 6). Aimed at the entry load without the barrier: retail's slot
// load sits ahead of the index mask, where a loop's invariants would be placed, so the body as a one-pass loop, each
// form without the barrier: `long n = 1; do { ... } while (--n);` 44; `for (long i = 0; i < 1; i++)` 44; the same on
// a `short` 44; on an `unsigned char` 44; `long n = 1; while (n-- > 0)` 44; the `do` round the two arms and the final
// 0x450 store only 44; `for (long i = 0; i < 2; i++) { ...; break; }` 44 (208 B each, the barrier-free code: a loop
// with a constant trip count is removed before any invariant is hoisted, whatever the counter's type or direction).
// The four other retail functions that open with this sequence (0x1ab880, 0x1b4490, 0x1b7860 and 0x2570f0, all
// matched) each use the second parameter on every path out of the entry block, so none of them shows a source shape
// for a conditional use loaded at entry. Body unchanged.
// M3 lane 14 r199 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Allocator view on main: the slot is one
// candidate with two references over the second and third blocks only (ECX), not live from the entry block, which fits
// its late load. Forms, with the barrier: a do-nothing reference to the state after the final 0x450 store 6; the state
// formed after the barrier as element 0 of the slot view 6; the third parameter left unnamed 6; the 0x50c test as
// `!= false` 6; the flags test as `(flags & 4) != 0` 6 (all five the same code). Re-measured (listed above): the busy
// field in a named long after the barrier 6; the flags test as `(flags >> 2) & 1` 6; no barrier with the busy test in
// a bool 44 (208 B). Body unchanged.
// M3 lane 2 r194 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the actor index typed `dword` (the table
// entry cast) 6; the index `long const` 6; `__assume(state != NULL)` after the barrier 6 (all three the same code); the
// slot's data block through `slot->unknownc` as a view with offsets 0xc lower, declared after the actor and the barrier
// 29 (205 B: the slot loads after the compare and ESI is pushed in the entry block); a second barrier ahead of the final
// 0x450 store 41 (187 B: the tail stores merge). Diagnostics (reverted at once, not keepable): the busy test held in a
// bool after the barrier with a volatile slot read between it and the branch 29 (205 B: the read stays after the compare,
// the pool's data folds into the add and ESI is pushed at entry), without the barrier 49 (210 B), with a second barrier
// ahead of the read 48 (210 B); so a parameter load placed after the compare is not moved ahead of the mask either.
// Body unchanged.
// M3 lane 7 r273 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Allocator view: the slot is one candidate over
// the NONE block and the flags arm only (ECX), not live in the entry block; twenty single entry-block scheduling decisions
// give 6 each. Diagnostic (never in the tree): a slot read in the join block puts the load in the entry block, but the
// 0x26c load is then hoisted into ECX ahead of the add, so the slot load can only follow the compare. Forms: a second
// `actor_get` for the flags arm's stores, with the barrier, 48 (211 B); the flags test through a new file-local inline
// predicate taking the state 6; the 0x50c test through a second `actor_get`, with the barrier, 44 (208 B); two lookups at
// the top (0x1c10f0's shape), the busy test on the first and every store through the second, with the barrier 6 (same
// code), without it 44 (208 B). Body unchanged.
// M3 lane 5 r295 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Allocator view: the slot is candidate #1
// over the NONE block and the flags arm only (two references), so its load follows the busy test. Forms: the actor
// through the existing actor_datum_get (squads.h) viewed as the actor, with the barrier 6 (same code), without it 44
// (208 B); the state `s_slot_4c const *` with the barrier 6 (same code); the flags arm's point copy ahead of the 0x420
// and 0x41c stores 40 (207 B); the 0x44d store first in the flags arm 15. Body unchanged.
// M3 lane 1 r216 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state's flags byte typed `char` 6; the
// point copied as the target's vector member 6 (both the same code); no barrier, the busy test inverted with an empty
// then-arm 44 (208 B); no barrier, the busy field in a named long after the lookup 44 (208 B). With the pool's data read
// into a named pointer, the barrier right after that read, a two-use data-block view of the slot and the lookup written
// out on the named data 18 (205 B: the slot loads in the entry block and the 0x26c compare stays in memory, with no +0xc
// temporary left, but the pool takes EAX, the data base ECX and the slot EDX, and the index loads after the barrier); the
// masked index named first 18 (same code); the view ahead of the barrier or ahead of the pool read 18/18; the plain cast
// in place of the view 10; the view with no barrier 50 (210 B); the view after the written-out lookup 47 (207 B).
// Allocator view of the 18 form: the named data base is a candidate (12) ranked above the slot (10); in a
// forced-ranking search the slot ranked first reaches 5 at best (the index load still follows the barrier), so that
// family cannot match. Body unchanged.
// M3 lane 13 r207 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state copied from the slot parameter
// by a 4-byte memcpy after the lookup, ahead of the barrier, 6; the same memcpy ahead of the lookup with no barrier 44
// (208 B); the memcpy after the barrier 6; the state assigned inside the flags test's condition, with the barrier, 6; the
// memcpy at the head of the NONE block with no barrier 44 (208 B). The memcpy'd local is turned back into a plain copy
// and propagated like the other copy forms above. Body unchanged.
// M3 lane 1 r220 (H2M_FAST with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Allocator view without the barrier: the
// slot is candidate #1 over the second and third blocks only, with no split piece, so its load is placed at its first
// use. Forms: the flags arm's point copy through the existing real_point3d_set, with/without the barrier 42/51 (213/216
// B: float loads and stores); the flags arm ending in its own 0x450 store and `return`, the other arms unnested, without/
// with the barrier 46/14 (212/209 B); the busy actor as an early exit with the slot cast at each use and no state local,
// no barrier, 46 (212 B); the 0x86 field read into a `short` local ahead of the barrier 48 (210 B). Body unchanged.
// M3 lane 1 r221 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Aimed at the open lead, a loop that is
// removed only after the slot's load is placed, each without the barrier: the body in `do { ...; final store } while
// (actor->unknown450 != 0x6000086)` 44 (208 B: the store is forwarded to the test and the loop folded early); the masked
// index named and `do {...} while (absolute_index != (actor_index & 0xffff))` 46 (212 B); `while (busy == NONE) { arms;
// final store; return; }` then the final store 46 (212 B). The arms with early returns in a file-local `static inline`
// routine taking (actor, state), the lookup and the final store in the caller: 194 (48 B, the link keeps it a call),
// but the caller's entry is then retail's exactly through the add (first difference +0x1e: the slot into ECX right
// after the data load as the routine's second register argument, the actor in EAX, the data base in EDX), and retail's
// body reads as that routine's would with the actor in EAX and the state in ECX; with the barrier 198. The same routine
// `__forceinline` 44 (208 B), with the barrier 6 (same code); its state parameter as `s_slot_4c const *const &` 44, the
// actor by reference too 44, with the lookup as the argument and a second lookup for the final store 77 (229 B); the
// lookup and busy test in an inline routine returning the actor and a bool through a pointer 44. Diagnostics (reverted
// at once): the parameter cleared or overwritten right after the state copy, state first or actor first, 44 each, with
// the barrier 6 (the dead store goes first and the copy is propagated as before). Reading: retail's slot value is a
// copy made in the entry block the way an outgoing register argument is, with a block boundary after the add; every
// inlined spelling propagates the copy to the first use after the branch. Body unchanged.
// M3 lane 16 r248 (reduced-image screen with 0x1ba3f0 and 0x1ba5c0, MATCH each run; control 6). The allocator lists the
// slot as live over B2..B3 (its first reference is the flags test), so its load follows the busy test's branch; retail's
// ECX copy is live from the entry block. Forms without the barrier: the state through an integer cast 44 (208 B); a
// second const pointer for the point copy 44 (208 B); the flags test through the slot's data block with the point through
// the state 44 (208 B). With the barrier: the busy field read into a `long` after the lookup, ahead of the barrier 49
// (210 B); diagnostic, an implied `&& state != NULL` after the flags test 6 (same code, folded). Body unchanged.
// M3 lane 8 r292 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). The slot parameter typed as the
// state record at the definition (the table entry cast to the list type, no state local): with the barrier 6 (same
// code), without it 44 (208 B); `const` on it with the barrier 6; the actor declared then assigned, no barrier, 44;
// the third parameter unnamed, no barrier, 44. The parameter's type does not move its load. Body unchanged.
// M3 lane 5 r306 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), all with the barrier: the state
// declared at the top and assigned at the head of the NONE block 6 (same code); a second barrier at the head of the
// NONE block 7; the busy field bound to a `long const &` after the barrier 6 (same code); the busy test on a second
// actor lookup 53 (212 B); the flags arm's point read into a `point3f` local before the copy 41 (209 B). Diagnostic
// (not a trial): the body alone in a file of its own built without whole-program code generation, no barrier, 44
// (208 B), the same code as the whole-program build without the barrier, so retail's entry-block slot load is not a
// sign of a separately compiled file. Body unchanged.
// M3 lane 2 r210 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): a second barrier ahead of the
// lookup (state, barrier, lookup, barrier) 6; the busy test as one flat chain with an empty first arm (`if (busy !=
// NONE) {} else if (flags & 4) ...`) with the barrier 6; the actor bound to a `s_actor_view *const &` after the lookup
// 17 (209 B: the 0x41c store moves ahead of the point setup); the state bound to a `s_slot_4c *const &` at the top 6; a
// second named copy of the actor after the barrier for every store 6 (the 6s the same code). Body unchanged.
// M3 lane 4 r320 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state cast through a 64-bit integer
// round trip, first with the barrier 6, after the actor without/with the barrier 44 (208 B)/6 (folded); `__assume(actor !=
// NULL)` and the state picked as `actor ? state : NULL` after the lookup, with/without the barrier 6/44; no top barrier,
// the state and then the barrier at the head of the NONE block 43 (208 B); the lookup written out with the barrier
// between the masked index and the multiply 44 (208 B); the pool's data in a local, the barrier, then the index
// arithmetic 10 (205 B, first +0x0). Body unchanged.
// M3 lane 1 r226 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the barrier as the read-only
// intrinsic 48 (210 B: this compiler emits it as a call), as the write-only intrinsic 6 (same code); the busy test as
// an unsigned compare with 0xffffffff, with the barrier, 6 (same code); the state through a new file-local template
// accessor on the slot, no barrier, 58 (216 B); the state by a pointer cast, no barrier 44 (208 B), declared after
// the actor with the barrier 6 (same code); `__restrict` on the state does not build here. Body unchanged.
// M3 lane 14 r213 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6, no barrier 44), aimed at a second
// definition of the parameter itself, which the local-cursor forms above never gave it: the slot parameter advanced to
// the point in the flags arm (`slot = (s_slot *)&state->point;`, the copy through it), without/with the barrier 44 (208
// B)/6 (same code); the same with no state local 44; the third parameter's home given the slot and the state cast from
// it, first or after the lookup, no barrier, 44/44; the parameter rebased to its data block after the lookup with the
// state 0xc below it, no barrier, 44 (the add folds away); the state NULL for a busy actor and the slot otherwise, then
// tested, no barrier, 50 (212 B); the state as a reference local to the slot view, no barrier, 44; the flags and the
// point through constant member pointers, no barrier, 44, the point alone with the barrier 6 (same code); both pointers
// in a two-member const aggregate, no barrier, 44; the state assigned by a comma expression in the busy test's condition
// 44. A redefined parameter is split from its entry value, which is still propagated to the flags test, so the load
// stays behind the busy test. Body unchanged.
// M3 lane 1 r227 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Aimed at the score-2 capture form
// above, rebuilt (a file-local inline returning { index, slot, data base } in callback order, no barrier: 2, the held
// code): the capture's statements ordered index/data/slot 15 (the pool then takes ECX, but the data base takes ECX too
// and the slot EDX), data/index/slot 18, data/slot/index 18, slot/index/data 2, slot/data/index 4 (the pool in EAX, the
// index loaded after it); the data base passed as an argument ahead of the slot 2; the slot taken as `s_slot *const &`,
// index/data/slot 15, index/slot/data 2; on the index/data/slot form: the record's members index/data/slot 15; the
// record `const` 15; the state named after the actor 15; the masked index captured 15; the data base typed as the actor
// array 15; the record filled through a pointer 10; the flags test or the point copy reading the slot parameter, the
// other the capture, 15/15; the actor from the index parameter 64 (220 B); the state from the slot parameter 65 (221 B);
// the pool passed in and its data read in the capture, index/data/slot 15, index/slot/data 2, slot/index/data 2.
// Allocator view of the 15 form: the slot parameter and the pool each rank 28 from two references in the entry block,
// the pool first on its tie stamp (15 against 14); in a forced-ranking search the slot ranked one above the pool, or
// the pool one below, is a byte match, so that form needs one more slot reference or one fewer pool reference in the
// entry block. Body unchanged.
// M3 lane 4 r322 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), aimed at a reference to the slot in
// the entry block that emits no code: `__assume(state != NULL)` after the state cast with/without the barrier 6/44
// (208 B), after the lookup with the barrier 6; `__assume(slot != NULL)` first, no barrier, 44 (the assumptions are
// gone before registers are chosen); the 0x450 store written at the end of each arm and in an else for the busy
// actor, with the barrier, 14 (209 B); the busy test as an early return with its own 0x450 store, with the barrier,
// 14 (209 B). Body unchanged.
// M3 lane 2 r213 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). A scan of retail for this entry
// sequence finds only the four matched siblings listed above. Forms: the state as a reference to the parameter itself
// reinterpreted as the state pointer, no barrier, 44 (208 B); the point copied component by component z, y, x 33; the
// actor target's point address formed after the barrier at the top and the copy through it 9; a `* const` actor, the
// barrier, then a `const *const` state 6; the point copy through a source pointer formed in the arm 6 (the 6s the
// same code). Body unchanged.
// M3 lane 3 r372 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Allocator view on main:
// the slot is a candidate over the NONE block and the flags arm only (priority 10, ECX), so its load sits in front of
// its first use; retail's starts in the entry block. Forms: the busy test as an empty `!= NONE` arm with the rest in its
// else 6; the busy test written `NONE == actor->unknown26c` 6; the flags test as `(state->flags & 4) != 0` 6; the flags
// read into a `byte const` inside the NONE block and tested 6; the two other arms nested in an `else { if ... }` 6 (all
// the same code). Body unchanged.
// M3 lane 5 r312 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Allocator view of the
// capture forms above: the members of a three-dword record returned by an inline become register candidates defined
// where they are stored, provided every member is read, and the lookup through them is not folded into the busy load.
// Re-measured: the capture record filled slot/index/data 2, index/data/slot 15; the {actor, state} record 49 and 50.
// Forms, none with the barrier: an {actor, state} record from a file-local inline, read through references to its two
// members 52 (214 B); the capture record from an inline taking (slot, data, index), the pool's data passed as the
// middle argument, 15 (205 B, first +0xb: retail's instruction order exactly, with the data in ECX and the slot in EDX
// where retail has EDX and ECX); that with the slot stored into a second, unread member 65 (221 B: the record stays
// on the stack); a {slot, state, data} record from (slot, data) with the index read in the lookup 65 (221 B, the same
// stack record); the {actor, state} record from an inline taking (slot, actor_get(index)) 49 (210 B: the busy load is
// folded into the lookup again). Lead: on the 15 form a forced-ranking search finds a byte match with one decision,
// the data argument's candidate on EDX; it ties with the slot's at priority 28 and goes first because it is defined
// first (inlined arguments are evaluated right to left), so the open point is one more entry-block reference to the
// slot, or the slot defined ahead of the data without being live across the pool load. Body unchanged.
// M3 lane 2 r216 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). The arms in a routine taking
// (actor, state), the lookup and the final store in this function, no barrier: the routine as a plain external-linkage
// `inline` 197 (52 B, the link keeps it a call); `static` with no inline keyword 194 (48 B, a call, this function's
// entry retail's through +0x1e with the slot load in it); always-inline 44 (208 B); always-inline with the parameters
// (state, actor) 44 (208 B); the busy test kept here and only the three arms in an always-inline (actor, state)
// routine 44 (208 B). So only a call keeps the slot's copy in the entry block. Body unchanged.
// M3 lane 5 r314 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): one flat chain with the busy test
// repeated in each arm's condition, with/without the barrier 52 (215 B) / 57 (218 B); no state local, the slot cast at the
// flags test and at the point copy, with the barrier 6 (same code); the barrier alone at the very top, ahead of the state
// and the lookup, 44 (208 B); the barrier alone between the state and the lookup 44 (208 B). Body unchanged.
// M3 lane 2 r218 (reduced-image screen with 0x1ba3f0/0x1ba5c0/0x1f8640, all MATCH; control 6). The 0x50c arm as a call
// to the existing getter function_1f8640(actor_index) (a file-scope declaration), with the barrier, 48 (209 B: the call
// stays out of line); with `inline` on function_1f8640's one definition (match-only) 44 (208 B: inlined and folded into
// the first lookup, the barrier-free code; 0x1f8640 still MATCH), that without the barrier 44, with the state formed
// after the barrier 44, without the barrier and with the state formed at the head of the NONE block 44 (208 B each: the
// slot still loads after the jne). Body unchanged.
// M3 lane 16 r259 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). Allocator view: the slot is
// candidate 1 over the NONE block and the flags arm only; a forced-ranking search over 24 scheduler decisions finds
// nothing below 6, so only a reference to the slot in the entry block can move its load. Forms: the slot parameter
// typed as the state pointer with no local (the table entry cast to t_slot_list), with the barrier 6 (same code),
// without it 44 (208 B), with the barrier ahead of the lookup 44 (208 B); the parameter as `s_slot_4c &` with the
// barrier 6 (same code); the 0x50c arm through the existing function_1f8640(actor_index), no barrier, 52 (212 B: the
// call stays out of line). Body unchanged.
// M3 lane 1 r236 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the flags arm's point copied
// member by member x, y, z 33; the 0x86 and 0x50c arms nested in an `else` under the flags test, without the barrier,
// 44 (208 B); the 0x50c arm storing 0x420 before 0x41c 8; the flags arm storing 0x41c before 0x420 6; the barrier at
// the head of the flags arm in place of the top 44 (208 B, the barrier-free code). Re-measured: the 0x50c flag through
// a second `actor_get(actor_index)` 44; the nested arms with the barrier 6; the 0x86 test `> 6` 8. Body unchanged.
// M3 lane 8 r306 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the state as a const object
// reference `s_slot_4c const &state = *(s_slot_4c const *)slot` with the barrier 6, without it 44 (208 B); the actor as
// an object reference `s_actor_view &actor = *actor_get(actor_index)` with that state, with/without the barrier 6/44
// (208 B); the flags byte read into a local right after the barrier and tested 6 (the 6s the same code). Body unchanged.
// M3 lane 8 r307 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6): the point copy reading the slot
// parameter while the flags test reads the state 6 (same code); the point copied through a `point3f` value local in
// the arm 41 (209 B); the barrier, then the lookup, then the state 44 (208 B); the flags test as `(state->flags & 4)
// == 4` 6 (same code); the 0x86 test written `7 <= actor->unknown086` 6 (same code). Body unchanged.
// M3 lane 5 r320 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6), none with the barrier, aimed at a second
// definition of an inlined routine's own state parameter (earlier rounds redefined only this function's parameter):
// the arms in an always-inline (actor, state) routine whose state parameter is advanced to the point in the flags arm
// 44 (208 B); the same routine with the parameter cleared in an else for a busy actor 44; an always-inline routine
// taking (actor index, state) that looks the actor up, runs the arms and returns the actor for the final store 44; the
// NONE test held in a named bool 44; an always-inline (actor, slot) routine that casts the slot and then clears its own
// slot parameter 44 (all 208 B, the barrier-free code: the inlined parameter's copy is still propagated). Body unchanged.
// M3 lane 3 r381 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). The pool's data read into a
// local ahead of the state, then the barrier and the index arithmetic, 10 (205 B, first +0x0: the data loads first;
// lane 4 r320's order with the state first re-measured 10); the state first, the data local, the lookup and then the
// barrier 6 (same code); a second barrier between the actor and the state declared after it 6 (same code); a `state &&`
// guard ahead of the busy test 48 (209 B: the slot loads in the entry block but after the add, with a test); the actor
// declared `register` 6 (same code). Body unchanged.
// M3 lane 8 r310 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). The final 0x450 store moved up
// after the barrier, ahead of the busy test, 52 (189 B); the barrier moved from the top to after the final store 51
// (190 B); the point copied with `memcpy` (12 bytes) 6; the state formed from `&slot[0]` 6; the state formed after the
// barrier through `static_cast` via `void *` 6 (the 6s the same code). Body unchanged; the only difference is still the
// slot parameter's load, retail's in the entry block ahead of the index mask, ours after the busy test.
// M3 lane 15 r223 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Aimed at the slot's
// entry-block load through the seat-selection view at +0x1c that matched 0x1ba5c0 reads (its definition moved ahead
// of this function for the trial): the flags through the view and the point through the slot, with/without the
// barrier 6/44; the point read back through the view (`view - 0x1c`), the view after the actor, with/without the
// barrier 31/49; the view first, then the actor and the barrier 29 (205 B: the slot now loads in the entry block, but
// the pool goes to EDX, its data folds into the add and ESI is pushed at entry), without the barrier 50; the actor,
// the barrier, then the view 29; the view, the barrier, then the actor 51 (210 B). The view grown by the point at its
// +0x18 and every read through it: the view first with/without the barrier 29/50, after the actor 31/49; the state
// cast with the view taken from its +0x1c field after the barrier 29, ahead of the actor 29, between the actor and
// the barrier 31. A forced-ranking search on the 29 form (24 single decisions) gives nothing below 29: the folded data
// load and the entry push are not register choices. Lead: the view is the first form here that loads the slot ahead
// of the compare without a record; retail loads it after the pool's data load, which stays separate. Body unchanged.
// M3 lane 5 r323 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6): an always-inline (actor,
// state) routine for the busy test and the arms whose state parameter is advanced to the point in the flags arm, with
// the barrier ahead of the call, 6; the same routine given the slot cast as its argument with no state local 6; the
// same routine with the barrier at its own head and none in this function 6; the state as a pointer reference bound
// to the slot parameter, with the barrier, 6 (the 6s the same code); the flags test inverted with the 0x86 and 0x50c
// arms nested in its then-arm and the flags arm in the else 38 (209 B). Body unchanged.
// M3 lane 6 r318 (reduced-image screen with 0x1ba3f0/0x1ba5c0/0x1f8640, all MATCH each run; control 6): the state
// initialised NULL and assigned from the slot after the lookup, without/with the barrier after it, 44 (208 B)/6 (same
// code); the 0x50c arm through function_1f8640(actor_index) with a file-scope `__forceinline` declaration, with the
// barrier 48 (209 B: the call stays out of line, so that declaration in the calling file does not expand a function
// defined in another file), without it 52 (212 B), that with the NULL-initialised state 52. Body unchanged.
// M3 lane 8 r314 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Allocator view: the slot is
// candidate #1 over the NONE block and the flags arm only (ECX, priority 10), so its load sits at its first use; the
// no-barrier code (44, diagnostic) folds the 0x26c load into the address and takes ECX for it, which is free only
// because the slot is not yet live. Forms, with the barrier: the point copied member by member 33; the state declared
// at the head of the NONE block 6 (same code); `(void)list;` after the barrier 6 (same code); a second barrier ahead of
// the point copy 10; the flags arm's 0x41c store ahead of the 0x420 store (the order every other writer of the pair
// uses) 6. Body unchanged.
// M3 lane 16 r269 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH; control 6). A forced-ranking search over 30
// scheduling decisions (the only kinds the difference offers: one colour pass, three picks) finds nothing below 6: the
// slot's load sits in the NONE block, so no decision inside the entry block can reach it. Forms, each with the barrier:
// the point bound to a `point3f const &` after the barrier, copied through it in the arm, 6; the same reference ahead of
// the lookup 6; a `point3f const *` to the point formed first, ahead of the state, 6 (the address sinks to its use each
// time, the same code); the flags test through TEST_FIELD_BIT on `(flags >> 2) & 1` 6 (a repeat of an earlier form); the
// final 0x450 store through a second lookup 71 (226 B). Diagnostic, not keepable: the state advanced to the point in the
// flags arm (a second definition) 6, same code. Body unchanged.
// M3 lane 8 r318 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Allocator view on main: the actor
// is candidate #2 over every block (EAX), the slot #1 over the NONE block and the flags arm only (ECX, priority 10); the
// barrier-free code differs from retail only where ECX is free for the 0x26c load, so retail's slot is live from entry.
// Forms aimed at a state pointer defined in the entry block by the busy test itself: the state picked as `busy == NONE ?
// slot : NULL` after the barrier and tested 57 (215 B); the same pick ahead of the barrier 62 (218 B); the state NULL by
// default and set to the slot under the busy test, then the barrier, then tested 57 (215 B); the state from the slot and
// cleared under `busy != NONE`, then the barrier, then tested 59 (216 B); that without the barrier 50 (212 B). Each adds
// the null test of the state. Body unchanged.
// M3 lane 8 r319 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6), aimed at a slot read pinned in
// the entry block: the state read once through the parameter's own address (`s_slot *const *` bound to `&slot`), first
// or after the lookup, with the barrier, 6/6 (same code: the address folds away before the load is placed), first with
// no barrier 44 (208 B); the state through a volatile read of the parameter, first 29 (205 B: the slot loads ahead of
// the mask but the pool's data folds into the add and ESI is pushed at entry), after the lookup and ahead of the
// barrier 31 (207 B: retail's load order, pool ECX, data load, slot ECX, but the data takes ESI and the mask and
// multiply go first), after the barrier 29; the after-lookup read with no barrier 49 (210 B). A forced-ranking search
// on the 31 form (24 single decisions) gives nothing below 16. Body unchanged.
// M3 lane 13 r235 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6): the final 0x450 store
// through a `dword *` to the field formed after the lookup, with/without the barrier 17 (209 B)/46 (212 B); the index
// parameter typed `dword` (the table entry cast), with/without the barrier 6 (same code)/44 (208 B); a second barrier at
// the top of the flags arm 9. Body unchanged.
// F624. The slot still loads after the +0x26c branch. One fallback update with rank choosing
// both fields 49 through the payload, 33 through the slot. Optional point or rank selects active
// mode 46, payload without the barrier 55. Separate point and rank decisions before the writes
// 77, payload without the barrier 57. Without the barrier, a four-way priority query 46 through
// the slot, 50 through the payload. The payload with function_1bca20 for the last arm 55, the
// joint fallback with function_1f8640 74. Both calls stay. The payload loads the slot early
// but puts the pool in EDX and saves ESI before the branch.
// AC755. Returning a point after the actor fallbacks scored 49, reporting the need for fallback 44.
// copy_vector from the slot or its direction payload scored 33/43, with the owner byte and ordinary
// lookup 43/47. Gating on the writable point or vector scored 40/43. An embedded s_seat_selection
// and direction scored 29 through the payload and 6 through the whole record. Returning permission to
// install the direction scored 45, passing selection and direction separately 44/50 through record
// and payload. The whole record still loads after the branch. The payload folds the data load into the add.
// M3 lane 6 r325 (fast screen with 0x1ba3f0 and 0x1ba5c0, MATCH each run; control 6). A file-local inline filling an
// {index, data base, slot} local returned by value, no barrier: filled index, slot, data 2 (first +0x5, the pool
// pointer in EDX; not kept: a one-caller helper returning copies of pointers), filled index, data, slot 15 (first
// +0xb). On the index, data, slot form: the point copied component by component 27 (205 B, first +0x3c: the entry is
// retail's), with a named destination pointer for the point 17; the local also holding the pool pointer 49 (210 B); the
// point through a by-value accessor 36 (209 B); the flag test through a predicate 15; the actor lookup taking the local
// by value 15; the state through a by-value accessor at each use 15; the flag test and its arm in inlines taking the
// local by value 15; a constructor-built local returned 10. A {data, slot} local with the index read directly 46 (206
// B); {index, data} with a plain state 7 (first +0xb); a whole copy of the local made inside the function, the flags
// read from the copy and the point from the original, 15. Without the local: the point through a by-value setter 50
// (212 B); the state as `busy == NONE ? slot : NULL` 63 (221 B). Compile-only screen of 372 combinations of which copy
// each use reads: best 2 differing instructions (the index, slot, data form). Allocator view on the index, data, slot
// form: the data's and the slot's first copies tie at weight 28 and the data, defined first, wins; the slot's second
// copy weighs 24 (14 + 4 + 6), so one more slot reference in the point arm would flip it; the component copy adds two
// (36) and fixes the entry but is not retail's whole-point copy. Two annealing rewrite searches from these forms (about
// 3,400 distinct variants) found nothing below the index, slot, data form. Body unchanged.
// M3 lane 5 r328 (fast screen with 0x1ba3f0 and 0x1ba5c0, MATCH each run; control 6 at 205 B). On the capture record
// from a file-local inline, no barrier, re-measured: filled index/slot/data 2, slot/index/data 2, slot/data/index 4,
// data/slot/index 18, index/data/slot 15; the {actor, state} record actor first 49 (210 B), state first 50. New: on
// index/slot/data the barrier added 2, the members declared slot, index, data 2 (both the same code); on index/data/slot
// the members declared in each of the five other orders 15 (same code), the flags test and the point copy both read
// through the record with no state local 15; the {actor, state} record with its members declared state, actor 49. A
// forced-ranking search on index/data/slot again finds one decision: the data one step lower (or on EDX) is a byte
// match; the data and the slot's copy tie at 28 and the data's later stamp (14 against 13) wins, whatever the members'
// declared order. Body unchanged.
// AC780. The slot still loads after the actor test. Returning both ends of the point copy
// scored 43 with the slot payload or whole slot, 61 for optional ends, 54 with admission
// separate. Returning the backing array with the handle or ordinal apart from the payload
// scored 15 with the payload before indexing, 46 after, 39 with an optional point. At 15
// the load is in place but ECX and EDX swap. With that lookup, copy_vector scored 34,
// real_point3d_set 44, a saved kind 40, the mask at both uses 39, the whole target 15.
// M3 lane 5 r330 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6), all with the barrier: the
// point copied through a named `point3f *` destination 9 (205 B); the state local `s_slot_4c const *` 6; the flags test
// through the slot cast in place, the state local kept for the point 6; the 0x86 and 0x50c arms nested in a plain
// `else` 6; the point read through a `point3f const &` bound in the flags arm 6 (the 6s the same code). Body unchanged.
// M3 lane 16 r278 (reduced-image screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6). Allocator view: the
// slot is one candidate over B2..B3 (ECX, priority 10) beside the actor over B1..B9, so its load is placed at B2's head.
// Forms, each with the barrier: a second definition of the state (`else state = NULL;` on the busy path) 6 (same code: the
// dead store goes before the copy is propagated); the flags arm's stores ordered 0x420, 0x41c, 0x44d, point 14 and 0x420,
// point, 0x41c, 0x44d 14; the 0x86 arm's 0x488 store first 9, between the 0x41c and 0x420 stores 8. Body unchanged.
// M3 lane 1 r259 (fast screen with 0x1ba3f0/0x1ba5c0, both MATCH each run; control 6): the 0x50c arm through
// function_1f8640(actor_index) with no state local (the slot cast at the flags test and the point copy), with the
// barrier, 48 (209 B); the flags byte and the point read from the slot's own data member at their raw offsets 6 (same
// code); the flags arm's 0x44d store first 15; a local tail view of the data block plus the 0x50c getter call, with
// the barrier 44 (207 B, first +0x5), without it 62 (216 B). Body unchanged.
// M3 lane 15 r242 (reduced-image screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6), each with the
// barrier: the state cast between the actor lookup and the barrier 6; the actor declared first and assigned after the
// state cast 6; the point copied through the slot cast in place with the flags test through the state 6; the flags test
// written `!= 0` 6; the busy field read into a named `long const` and tested 6 (the five the same code). Body unchanged.
// M3 lane 15 r243 (reduced-image screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6). Allocator view on
// main: entry block references only the actor; the slot is one candidate over the NONE block and the flags arm (two
// references, priority 10), so its load sits after the busy branch. A pair of dead stores to a second definition of the
// state (the point pointer taken, the state cleared) is removed before allocation (same view). Forms: the busy test
// written `NONE == ...` 6; the point flag read into a named bool after the lookup, ahead of the barrier, 38 (208 B); one
// flat chain whose first arm is an empty `!= NONE` arm 6; a second barrier at the NONE block's head 7; the flags bit
// written `(1 << 2)` 6 (the 6s the same code). The third parameter typed `long` like the sibling's does not compile (the
// handler table's entry type). Body unchanged.
// M3 lane 15 r244 (reduced-image screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6), each with the
// barrier: the handler returning the actor pointer (the table entry cast) 14 (209 B: each exit gets its own return
// copy); the actor index parameter typed `dword` 6; the slot held in a local two-view overlay (slot pointer / state
// pointer) read for the flags test and the point copy 6 (kept in a register, the copy still propagates); the state
// view's flags member typed `char` 6; the three arms' 0x41c/0x420 pair through one file-local inline setter 6 (the 6s
// the same code, so the flags arm's store order does not follow the source). The slot still loads after the busy
// branch in every form. Body unchanged.
// M3 lane 15 r245 (reduced-image screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6): the point flag
// test held in a named bool inside the NONE block 6; the busy test held in a `bool const` after the barrier 6 (both the
// same code); the barrier moved from after the lookup to the NONE block's head 43 (208 B, first +0xd); the point copied
// through a by-value `point3f` local in the flags arm 41 (209 B); the named bool with the barrier at the NONE block's
// head 43 (208 B). The slot still loads after the busy branch in every form. Body unchanged.
// M3 lane 5 r343 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6). Diagnostics, each reverted
// at once: the state from a volatile read of the slot parameter at the top with the barrier 29; the same read after
// the lookup with no barrier 49 (210 B); a forced-ranking search on the 29 form over 20 single decisions found none
// below 29. Forms with the barrier unless said: the `(word)` index lookup re-measured 10 without the barrier and 48 with
// it; that with the volatile slot read (diagnostic) 32 (206 B); the pool's data named first, then the state, then the
// written-out lookup, then the barrier 6; the flags byte in a named byte after the barrier re-measured 6; the 0x50c
// test as a condition declaration (`else if (bool const engaged = ...)`) 6; the 0x86 and 0x50c arms nested in an else
// block with the 0x86 field in a `short const` there 6; no state local at the top, the flags test through the cast
// slot and the state declared inside the flags arm 6; the 0x86 test as a condition declaration 6 (each 6 at 205 B,
// first +0xd). The slot still loads after the busy branch. Body unchanged.
// M3 lane 16 r289 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B): with the barrier,
// the flags arm's stores ordered 0x44d, point, 0x420, 0x41c 39 (207 B); the flags and 0x86 arms each ending in their own
// 0x450 store and `return`, the later tests as plain `if`s, 14 (209 B), the same without the barrier 46 (212 B); the
// flags arm alone ending in its own store and `return` 14 (209 B); the point bound to a `point3f const &` after the
// barrier with the state there 6 (same code). The slot still loads after the busy branch. Body unchanged.
// M3 lane 1 r266 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B), each with the
// barrier: the busy test repeated in each arm of one flat chain (`busy == NONE && ...`) 52 (215 B: the 0x26c field
// is loaded into ECX and compared in a register); the busy test held in a `bool` tested in each arm 50 (212 B, a
// `sete`); the flags arm copying the point ahead of its three stores 40 (207 B); the 0x86 test written `7 <= ...` 6;
// the state pointer formed after the barrier 6 (both the same code). Diagnostics re-measured (a volatile read of the
// slot parameter, reverted): with the barrier, the read placed after it 29 (205 B: it lands after the compare and ESI
// is pushed at entry). Allocation reading of lane 7 r212's 31 form: the data base is a scratch temporary that finds
// EAX, ECX and EDX busy at its pick, so it takes ESI. The slot still loads after the busy branch. Body unchanged.
// M3 lane 1 r267 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B). The state held in
// a one-pointer record passed by value, the arms and the final store in a file-local routine: the record built by a
// constructor from the slot at the call, the routine plain `inline` taking (actor, record) 208 (39 B: it stays a
// call), (record, actor) 207, the actor index in place of the actor 232 (17 B); the routine `__forceinline`, no
// barrier, (actor, record) 44 (208 B), (record, actor) 44, (index, record) 44; with the barrier at the routine's top
// 6 and 6 (main's code). The handler's own slot parameter typed as that record by value (the table entry cast): the
// body reading `slot.state` with the barrier 6 (main's code), without it 44; the parameter handed by value to the
// `__forceinline` routine, (actor, record) 44, (record, actor) 44. The record folds to the plain pointer in every
// form, so the slot still loads after the busy branch. Body unchanged.
// F653. Payload/whole slot. Cancelling a pending direction source on occupancy
// or fallback scored 42/38, cancelling the recipient 41/38. Publishing the flag
// and rank results as validity scored 47/43, including eligibility 63/56, using
// the masked kind 52/42. Resolving all three outcomes before writing scored
// 57/49, carrying the signed fallback rank 47/45, choosing the direction or
// rank address 51/51. The payload loads at +0xa and saves ESI before the test.
// The whole slot still loads after the branch.
// M3 lane 1 r268 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B), each with the
// barrier: the masked point flag in a named short, tested and stored as the 0x420 kind, 42 (206 B, first +0xd); the
// kind stored as `state->flags & 4` in the arm 41 (205 B); the flags test through a `byte const *` to the state's flags
// formed ahead of the actor 6; the final 0x450 value in a named `long const` 6; the 0x86 field read into a `short const`
// ahead of the flags test 6; the point arm through a file-local inline taking the actor and the point's address 6 (the
// four 6s the same code). The slot still loads after the busy branch. Body unchanged.
// M3 lane 1 r271 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B). Records returned
// by value from a file-local inline, no barrier unless said. An {index, slot} record with the lookup through
// actor_get, filled either way round, 50 (210 B), with the barrier 29 (205 B). An {index, data, slot, slot again}
// record with the flags read through one slot member and the point through the other: filled index, data, slot, slot
// 45 (209 B), the members used the other way round 44, the second copied from the first 45, the data filled between
// the two slots 44 (the two copies stay apart and ESI is pushed at entry). An {index, data, slot} record with the data
// read again in the lookup 65 (221 B). The three-member record built from a first {index, slot} record: with the data
// as an argument after it 2, ahead of it 2, from a named local 2, read inside the inline 2, read there ahead of the
// index 2 (each first +0x5, the pool pointer in EDX, the held form's code); built from a first {index, data} record
// and the slot 15. Two separate records, {index, data} then {index, slot}, 15 (205 B, first +0xb: retail's instruction
// order with ECX and EDX swapped); {index, slot} then {index, data} 2. An {index, data} record with a plain state 7; a
// {slot, data} record with the plain index 46 (206 B). The three-member record filled by its constructor 10, that
// constructor called inside an inline 10; the state named from it 15; its data typed as the actor array and its index
// masked at capture 15; an {actor, state} record whose actor comes from an inner {index, data} record 15; a second
// record copied from the first for the flags 66 (222 B). Reading: whichever of the data and the slot is captured first
// keeps the lead, so the slot ahead of the data gives ECX to the slot but EDX to the pool, and the data first gives
// ECX to the data; retail has the pool and then the slot in ECX. The 2 is not kept: a one-caller record with no match.
// Body unchanged.
// M3 lane 16 r296 (fast screen with 0x1ba3f0 and 0x1ba5c0, both MATCH each run; control 6 at 205 B, +0xd). `if
// (!pointer) __assume(0);` tests in place of the barrier, to leave a block boundary behind the lookup: the actor alone
// 44; the actor then the state 44; the state then the actor 44; the state tested ahead of the lookup, then the actor
// 44; the state alone after the lookup 44; both in one test 44; the actor declared first with both tested 44 (each 208
// B: the tests fold away and leave no boundary, so the slot loads after the busy branch and ESI is pushed at entry);
// both tests with the barrier kept 6 (main's code). Body unchanged.
// @retail 0x1ba8c0
void __stdcall function_1ba8c0(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_slot_4c *state = (s_slot_4c *)slot;
	s_actor_view *actor = actor_get(actor_index);
	_ReadWriteBarrier();

	if (actor->unknown26c == NONE)
	{
		if (state->flags & 4)
		{
			actor->unknown420 = 4;
			actor->unknown41c = 3;
			actor->unknown424.point = state->point;
			actor->unknown44d = true;
		}
		else if (actor->unknown086 >= 7)
		{
			actor->unknown41c = 3;
			actor->unknown420 = 2;
			actor->unknown488 = true;
		}
		else if (actor->unknown50c)
		{
			actor->unknown41c = 2;
			actor->unknown420 = 0;
		}
	}
	actor->unknown450 = 0x6000086;
}
#pragma function(_ReadWriteBarrier)

/* the unit fields function_1ba990 reads */
struct s_unit_1ba990
{
	byte unknown000[0x84];
	real unknown084;
	vector3f velocity;
	byte unknown094[0xec - 0x94];
	real unknownec;
	byte unknownf0[0x10a - 0xf0];
	word unknown10a_0 : 2;
	word flag10a_2 : 1;
	word unknown10a_3 : 13;
};

/* unknown_0259d0's distance_sq3f (0x24550), inlined */
static inline real distance_squared3d_1ba990(point3f const *a, point3f const *b)
{
	vector3f v;
	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	real sum = v.k * v.k;
	sum += v.i * v.i;
	sum += v.j * v.j;
	return sum;
}

/* whether the unit is close enough to the actor (and slow enough) for it */
// @retail 0x1ba990
bool function_1ba990(long actor_index, long unit_index, bool force, real near_radius, real far_radius, bool use_near_radius)
{
	s_actor_view *actor = actor_get(actor_index);
	s_unit_1ba990 *unit = (s_unit_1ba990 *)object_get(unit_index);
	bool result = false;

	if (TEST_FIELD_BIT(unit->flag10a_2))
	{
		result = false;
	}
	else if (force)
	{
		result = true;
	}
	else if (0.1f > unit->unknownec)
	{
		result = false;
	}
	else
	{
		real radius = use_near_radius ? near_radius : far_radius;
		point3f position;

		function_b9dd0(unit_index, &position);
		if (distance_squared3d_1ba990(&actor->position, &position) < radius * radius)
		{
			result = true;
			if (!use_near_radius && length_sq3f(&unit->velocity) > 0.25f)
				result = false;
		}
	}
	if (0.5f > unit->unknown084)
		return false;
	return result;
}

__declspec(noinline) bool function_f5dc0(long object_index);
long function_25d810(long object_index, long actor_index, bool create);
bool __stdcall function_25c230(long actor_index, long prop_ref_index, short unknown);

/* a player as slot test 0x4d sees it */
struct s_player_unit_view
{
	byte unknown00[0x2c];
	long unit_index;
};

short actor_behavior_find_level(long owner_index, short type);
struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

/* slot test 0x4d: the actor boards the vehicle of a friendly player near
   enough to it */
struct s_1b99d0_unit_flags
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word remaining : 13;
};

struct s_1b99d0_tag_flags
{
	dword lower : 18;
	dword bit18 : 1;
	dword upper : 13;
};

struct s_node_view;
void function_26be00(long actor_index, s_iterator *iterator);
s_node_view *function_26be30(s_iterator *iterator);
bool function_26c120(long actor_index);
long function_1e4a50(long character_index);
void __stdcall function_26c2d0(long prop_index);
void function_270590(s_path_source *source, s_type_c3b527 const *point, long node_index);

// @retail 0x1b99d0
short __stdcall function_1b99d0(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_46fbe4;
	if (!actor->unknown224 && !actor->unknown225 && actor->unknown040 && actor->unknown858 == NONE &&
		function_26c120(actor_index) && actor->prop_index != NONE)
	{
		long selected = NONE;
		real best_score = 10.0f;
		s_prop_node_view *base = prop_node_get(actor->prop_index);
		real range_low;
		real range_high;
		byte *properties = (byte *)function_1e4a50(actor->unknown054);
		s_iterator iterator;
		function_26be00(actor_index, &iterator);
		function_26c180(actor_index);
		if (properties && actor->unknown27c.unknown10 != NONE && actor->unknown278[0])
		{
			byte *buffer = ai_scratch_buffer_get();
			bool prepared = false;
			s_prop_node_view *node = (s_prop_node_view *)function_26be30(&iterator);
			while (node)
			{
				if (node->type == 4 && node->unknown24 >= 1 && node->unknown24 <= 2)
				{
					s_slot_object_view *vehicle = object_get(node->object_index);
					s_vehicle_tag_view *tag = (s_vehicle_tag_view *)g_4e3b44[vehicle->tag_index & 0xffff].bytes;
					if (!TEST_FIELD_BIT(((s_1b99d0_unit_flags *)((byte *)vehicle + 0x10a))->bit2) &&
						!TEST_FIELD_BIT(((s_1b99d0_tag_flags *)((byte *)tag + 0x1ec))->bit18) &&
						vehicle->unknown3a0 != NONE && function_1b8f30(actor_index, node->object_index))
					{
						if (tag->unknown1f0 != 6 || function_1b9200(node->object_index, actor->prop_index))
						{
							real ownership_weight = vehicle->unknown3a0 == actor->unknown030 ? 0.75f : 1.2f;
							real type_weight = tag->unknown1f0 == 6 ? 1.5f : 1.0f;
							real state_weight = 1.0f;
							if (actor->unknown086 >= 8)
								state_weight = 1.5f;
							else if (actor->unknown086 < 6)
								state_weight = 0.75f;
							real score = node->unknown28 * state_weight * type_weight * ownership_weight;
							if (score < best_score)
							{
								s_prop_state_view *state = prop_node_state(node);
								function_26c2d0(iterator.index);
								if (*(long *)((byte *)state + 0x44) != NONE)
								{
									if (!prepared)
									{
										s_path_source source;
										s_path_settings settings;
										memset(&source, 0, sizeof(source));
										source.radius = *(real *)(properties + 4);
										source.unknown04 = 1;
										source.object_index = NONE;
										source.unknown0c = NONE;
										source.unknown4c = 0.0f;
										function_270590(&source, &actor->unknown27c.point, actor->unknown27c.unknown10);
										source.unknown45 = true;
										source.unknown48 = 15.0f;
										source.unknown28[0] = 1;
										s_prop_state_view *base_state = prop_node_state(base);
										*(point3f *)((byte *)&source + 0x2c) = base_state->position;
										*(real *)((byte *)&source + 0x3c) = 1.0f;
										*(long *)((byte *)&source + 0x38) = base->object_index;
										*(real *)((byte *)&source + 0x40) = 0.0f;
										source.unknown44 = false;
										function_1f9240(actor_index, &settings);
										function_271300((s_type_f17a25 *)buffer, NULL, &settings, &source, 0);
										function_2715a0(buffer);
										prepared = true;
									}
									real closest_distance;
									real path_distance;
									function_270750(buffer, *(long *)((byte *)state + 0x44), &state->unknown48,
										&path_distance, (long)&closest_distance, 0);
									if (path_distance < 15.0f && closest_distance > base->unknown28 * 0.5f)
									{
										best_score = score;
										selected = node->object_index;
										range_low = ownership_weight * 13.0f;
										range_high = ownership_weight * 16.0f;
									}
								}
							}
						}
					}
				}
				node = (s_prop_node_view *)function_26be30(&iterator);
			}
			if (selected != NONE)
			{
				if (function_f5dc0(selected))
				{
					byte *output = (byte *)slot;
					*(word *)(output + 0x1c) |= 1;
					*(long *)(output + 0x20) = selected;
					result = 0x5d;
				}
				else
				{
					s_slot_4c *output = (s_slot_4c *)slot;
					output->unknown28 = range_low;
					output->seat_index = NONE;
					output->unknown2c = range_high;
					output->unknown1c = selected;
					output->flags |= 0x29;
					result = 0x4c;
				}
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	return result;
}


// @retail 0x1b9640
short __stdcall function_1b9640(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_46fbe4;

	if (!actor->unknown224 && !actor->unknown225 && actor->unknown858 == NONE)
	{
		long vehicle_index = NONE;
		real near_radius = FLT_MAX;
		real far_radius = FLT_MAX;
		s_data_datum_iterator iterator;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (data_datum_iterator_next(&iterator))
		{
			s_player_unit_view *player = (s_player_unit_view *)iterator.datum;

			if (player->unit_index != NONE)
			{
				s_slot_object_view *unit = object_get(player->unit_index);

				if (unit->unknown1fc != NONE && !function_1df560(unit->team, actor->unknown024))
				{
					long outermost_index = function_1b8c80(unit->parent_index);
					s_slot_object_view *vehicle = (s_slot_object_view *)function_badc0(outermost_index, 2);

					if (vehicle && function_1b8f30(actor_index, outermost_index))
					{
						real scale = vehicle->unknown3a0 == actor->unknown030 ? 2.0f : 1.0f;
						real near_distance = 10.0f;
						real far_distance = 12.0f;

						if (function_1ba990(actor_index, outermost_index, false, scale * near_distance, scale * far_distance, false))
						{
							vehicle_index = outermost_index;
							near_radius = near_distance;
							far_radius = far_distance;
						}
					}
				}
			}
		}

		if (vehicle_index != NONE)
		{
			long prop_index = function_25d810(vehicle_index, actor_index, true);
			short slot_index;

			if (prop_index != NONE && prop_node_get(prop_index)->unknown24 < 1)
				function_25c230(actor_index, prop_index, 3);
			slot_index = actor_behavior_find_level(actor_index, 0x4c);
			bool already_assigned = slot_index != NONE && function_1b8c80(((s_slot_4c *)&actor->slots[slot_index])->unknown1c) == vehicle_index;
			if (!already_assigned)
			{
				s_slot_4c *state = (s_slot_4c *)slot;

				state->unknown1c = vehicle_index;
				state->unknown28 = near_radius;
				state->seat_index = NONE;
				state->unknown2c = far_radius;
				state->flags |= 0x29;
				result = 0x4c;
			}
		}
	}
	return result;
}

/* slot test 0x4e: the actor goes for the vehicle it was told to use */
// @retail 0x1b9890
short __stdcall function_1b9890(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_46fbe4;

	if (!actor->unknown224 && !actor->unknown225 && actor->unknown858 == NONE)
	{
		long vehicle_index = actor->unknown2e8;

		if (vehicle_index != NONE && actor->unknown2f0 && !function_f5dc0(vehicle_index) &&
			object_get(vehicle_index)->unknown34f > 0 &&
			function_1ba990(actor_index, vehicle_index, false, 20.0f, 24.0f, false))
		{
			s_slot_4c *state = (s_slot_4c *)slot;
			long prop_index = function_25d810(actor->unknown2e8, actor_index, true);

			if (prop_index != NONE && prop_node_get(prop_index)->unknown24 < 1)
				function_25c230(actor_index, prop_index, 3);
			long updated_vehicle = actor->unknown2e8;
			state->unknown28 = 20.0f;
			state->seat_index = NONE;
			state->unknown2c = 24.0f;
			state->unknown1c = updated_vehicle;
			state->flags |= 0x29;
			result = 0x4c;
		}
	}
	return result;
}

/* invites the clump members to the joint, the nearest first, when the
   object has more than one seat to take */
// @retail 0x1bb3a0
short __stdcall function_1bb3a0(long actor_index, long joint_index, long a, long b)
{
	long count = 0;
	short free_count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_4c_element *element = (s_4c_element *)element_502424_get(joint_index);
	point3f position;

	{
		short seat_count = 0;
		s_object_seat seats[0x40];

		function_c8a40(element->object_index, seats, &seat_count, 0x40);
		for (short i = 0; i < seat_count; i++)
		{
			if (!TEST_FIELD_BIT(seats[i].definition->flags.bit11))
				free_count++;
		}
	}
	function_b9dd0(element->object_index, &position);
	if (free_count > 1 && actor->unknown07c != NONE)
	{
		s_element_502420_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = element_502420_get(actor->unknown07c)->first_actor_index;
		iterator.index = NONE;
		while ((other = element_502420_member_next(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (actor != other &&
				(other->unknown26c == NONE || other->unknown26c == element->object_index && other->unknown266))
			{
				vector3f delta;

				vector3d_from_points3d(&position, &other->position, &delta);
				if (function_26eae0(joint_index, other_index, 3, (real)(1.0 / (length_sq3f(&delta) + 0.1f))))
					count++;
			}
		}
	}
	return (short)count;
}

// @retail 0x1bb530
void __stdcall function_1bb530(long actor_index, s_slot *slot, long index)
{
	s_slot_4c *state = (s_slot_4c *)slot;
	s_502424_element *element = element_502424_get(state->element_index);

	if (state->unknown1c == index || element->target.unknown0 == index)
	{
		state->unknown1c = NONE;
		element->target.unknown0 = NONE;
	}
}

s_slot_handler_0 g_47e954 =
{
	0x5f, 0, 0xbff, -2, 0, function_1b94c0
};

s_slot_handler_0 g_47e968 =
{
	0x60, 0, 0xbff, -2, 0, function_1b9500
};

long g_46fb8c = 0xbfe;

// retail sets mask at start-up (0x377cf0) from the constant at 0x46fb8c
s_slot_handler_0 g_47e97c =
{
	0x5e, 0, 0, -2, 0, function_1b9540
};
static c_slot_mask_initializer initialize_mask_47e97c(g_47e97c.mask, g_46fb8c);

long g_46fb90 = 0x7fe;

// retail sets mask at start-up (0x377d00) from the constant at 0x46fb90
s_slot_handler_0 g_47e990 =
{
	0x4d, 0, 0, -2, 0, function_1b9640
};
static c_slot_mask_initializer initialize_mask_47e990(g_47e990.mask, g_46fb90);

// retail sets mask at start-up (0x377d10) from the constant at 0x46fb90
s_slot_handler_0 g_47e9a4 =
{
	0x4e, 0, 0, -2, 0, function_1b9890
};
static c_slot_mask_initializer initialize_mask_47e9a4(g_47e9a4.mask, g_46fb90);

long g_46fb94 = 0x7fe;

// retail sets mask at start-up (0x377d20) from the constant at 0x46fb94
s_slot_handler_0 g_47e9b8 =
{
	0x4f, 0, 0, -2, 0, function_1b99d0
};
static c_slot_mask_initializer initialize_mask_47e9b8(g_47e9b8.mask, g_46fb94);

long g_46fb98 = 0x1ffe;

// retail sets mask at start-up (0x377d30) from the constant at 0x46fb98
s_slot_handler_2x g_47e9d0 =
{
	{
		{
			0x4c, 2, 0, -2, 0,
			function_1b9fc0, function_1ba4e0, joint_initiate, joint_leave, 1, {0},
			0, 0, function_1bb530, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)function_1ba090, (t_slot_release)function_1ba3f0, (t_slot_release)function_1ba5c0, slot_release_nothing, function_1ba8c0, (t_slot_proc4)function_1bb3a0,
	1, 10, 1.5f, 0x5b
};
static c_slot_mask_initializer initialize_mask_47e9d0(g_47e9d0.base.head.mask, g_46fb98);

/* slot type 0x4c's evaluate: fails when the element or its target is gone or ten seconds
   have passed; an actor in a vehicle finishes, unless the element has more than one member
   and the actor's +0x266 flag is set */
// @retail 0x1ba4e0
short __stdcall function_1ba4e0(long actor_index, s_slot *slot, bool active)
{
	short result = g_46fbe8;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_4c *state = (s_slot_4c *)slot;
	s_4c_element *element = (s_4c_element *)element_502424_get(state->element_index);

	state->unknown24++;
	if (element->object_index == NONE || state->unknown1c == NONE ||
		state->unknown24 > real_to_long(g_510c54->field_2_3 * 10.0f))
	{
		result = g_46fbe4;
	}
	else if (actor->unknown26c != NONE)
	{
		result = g_46fbe4;
		if (element->unknown7c > 1)
		{
			if (actor->unknown266)
				result = g_46fbe8;
			if (!element->unknown84)
				function_1fb7e0(0x39, actor_index, NULL, NONE, NONE);
		}
	}
	return result;
}

long __stdcall function_c7160(long unit_index, short seat_index, long vehicle_index, long marker_position, long position);
bool function_cc750(long unit_index, short seat_index);
bool function_cc7b0(long unit_index, short seat_index);
real normalize2d(point2f *vector);

/* the distance between two points on the ground plane */
static inline real distance2d(point2f const *a, point2f const *b)
{
	point2f offset;

	vector2d_from_points2d(b, a, &offset);
	return magnitude2d((vector2f const *)&offset);
}

struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};

/* whether the actor can take the seat, with the seat's entry point, the
   approach direction and a score for choosing between seats */
// @retail 0x1baae0
bool function_1baae0(long actor_index, long object_index, short seat_index, bool ignore_bonus,
	bool ignore_reserved, bool vertical, s_seat_approach_result *out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (function_1b8eb0(actor_index, object_index, seat_index, ignore_reserved))
	{
		point3f marker;
		point3f position;
		if (function_c7160(actor->unknown018, seat_index, object_index, (long)&marker, (long)&position) != NONE)
		{
			real bonus = 0.0f;
			vector3f direction;
			direction.i = marker.x - position.x;
			direction.j = marker.y - position.y;
			direction.k = 0.0f;
			if (normalize2d((point2f *)&direction) == 0.0f)
				direction = actor->unknown290;
			real distance;
			if (vertical)
			{
				vector3f offset;
				vector3d_from_points3d(&actor->position, &position, &offset);
				distance = sqrtf(length_sq3f(&offset));
			}
			else
			{
				distance = distance2d((point2f const *)&position, (point2f const *)&actor->position) >
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) ?
					distance2d((point2f const *)&marker, (point2f const *)&actor->position) :
					distance2d((point2f const *)&position, (point2f const *)&actor->position);
			}
			s_slot_object_view *object = object_get(object_index);
			if (object->type == 1 && !ignore_bonus && function_cc750(object_index, seat_index) &&
					TEST_FIELD_BIT(((s_vehicle_tag_view *)g_4e3b44[object->tag_index & 0xffff].bytes)->flags1ec.bit11))
				bonus = 50.0f;
			real dot = actor->unknown290.i * direction.i + actor->unknown290.j * direction.j;
			bool close = distance < 0.4f;
			bool facing = dot > 0.6f;
			bool approaching = distance < 1.1f && dot > 0.0f;
			real score = 10.0f / (distance + 1.0f) + bonus;
			if (function_cc7b0(object_index, seat_index))
				score += 200.0f;
			if (out)
			{
				out->point = position;
				out->direction = direction;
				out->score = score;
				out->close = close;
				out->facing = facing;
				out->approaching = approaching;
			}
			result = true;
		}
	}
	return result;
}

// @retail 0x1bb1d0
short function_1bb1d0(long actor_index, long object_index, s_object_seat const *seats,
    short count, bool reject_single, long *chosen_object, s_seat_approach_result *out)
{
    s_actor_view *actor = actor_get(actor_index);
    short result = NONE;
    if (actor->unknown26c != NONE)
    {
        if (actor->unknown26c == object_index && actor->unknown018 != NONE)
        {
            s_slot_object_view *unit = object_get(actor->unknown018);
            if (chosen_object)
                *chosen_object = unit->parent_index;
            result = unit->unknown1fc;
            if (out)
            {
                out->facing = true;
                out->approaching = true;
                out->direction = actor->unknown290;
                out->point = actor->position;
                out->score = 1.0f;
                out->close = true;
            }
        }
    }
    else
    {
        long best_object = NONE;
        real best_score = 0.0f;
        short eligible = 0;
        s_seat_approach_result best;
        for (short i = 0; i < count; i++)
        {
            s_object_seat const *seat = &seats[i];
            if (!TEST_FIELD_BIT(seat->definition->flags.bit11))
            {
                s_seat_approach_result approach;
                short seat_index = seat->seat_index;
                if (function_1baae0(actor_index, seat->object_index, seat_index, false, false, false, &approach))
                {
                    eligible++;
                    if (approach.score > best_score)
                    {
                        best_object = seat->object_index;
                        result = (short)seat_index;
                        best = approach;
                        best_score = approach.score;
                    }
                }
            }
        }
        if (reject_single && eligible == 1)
            result = NONE;
        else if (result != NONE)
        {
            if (chosen_object)
                *chosen_object = best_object;
            if (out)
                *out = best;
        }
    }
    return result;
}

struct s_seat_selection
{
    long object_index;
    short seat_index;
    byte flags;
    byte unknown7;
    short unknown8;
    byte unknowna[2];
    real near_radius;
    real far_radius;
};

bool function_2676d0(long actor_index);
bool function_1e2030(long actor_index);
short __stdcall function_c8b80(long object_index, s_object_seat *seats, short maximum_count);

// @retail 0x1b9e70
bool function_1b9e70(long actor_index, s_seat_selection *selection, bool reserved,
    s_4c_element const *element, s_seat_approach_result *out)
{
    bool result = false;
    bool search = false;
    if (selection->seat_index != NONE)
    {
        if (function_1baae0(actor_index, selection->object_index, selection->seat_index, false, !reserved, false, out))
            result = true;
        else
        {
            long seat_index = selection->seat_index;
            object_seat_unreserve(object_get(selection->object_index), seat_index);
            search = ((selection->flags >> 3) & 1) != 0;
            selection->seat_index = NONE;
            selection->object_index = NONE;
        }
    }
    else
        search = true;
    if (selection->seat_index == NONE && search)
    {
        s_object_seat seats[0x40];
        short count = function_c8b80(element->object_index, seats, 0x40);
        long object_index;
        bool reject_single = element->unknown85 && (!function_2676d0(actor_index) || !function_1e2030(actor_index));
        selection->seat_index = function_1bb1d0(actor_index, element->object_index, seats, count,
            reject_single, &object_index, out);
        if (selection->seat_index != NONE && object_index != NONE)
        {
            selection->object_index = object_index;
            return true;
        }
    }
    return result;
}


long function_baf40(long object_index);
bool __stdcall function_f5d10(long vehicle_index, long bit, bool set);
void function_26ee40(s_joint_behavior_state *behavior);
void function_1f86a0(long actor_index);

// score 3 (was 123): 861 bytes and the 0x14 frame now agree. The default object copy uses EDX
// instead of EAX at +0x1cb and +0x1d9. At +0x345 the failure branch skips the shared result move.
// Earlier at 123 the 0x20 mask was compared against 0x20 at both uses. The masked byte kept its
// magnitude and the length reached 861, but the frame was 0x10 against 0x14. BL held the mask,
// the loop entry stayed in memory and the actor index came in ECX instead of EDX.
// M3 lane 8 r261: the allocator ranks the mask byte (88) far above the loop entry, whose pieces rank 28 and 8, so the
// mask takes EBX; a forced-ranking search (40 links) found no single decision that moves it. Retail's loop lays the
// decline call out right after the 0x40 test and reaches one shared `same` test from both arms. Measured: the decline
// test as (unknown86 && !0x40) || ((unknown86 || mask) && !same) 235 (863 bytes, the flag is tested again instead of
// the jump being threaded); as unknown86 ? !(0x40 && same) : ... 123 (same code); its negated accept form 123; the
// iteration as a for loop 123; the entry declared in the while condition 123; the mask read before the element
// lookup 242.
// MiniMax D (11-20, round 132): no new form, no lower score (123): the body is unchanged. The frame is still 0x10
// against retail's 0x14 (retail spills the masked flags byte to its own stack byte and keeps the loop entry in EBX, this
// build keeps the mask in BL and the entry in memory), the actor index still arrives in ECX where retail keeps it in
// EDX, and the split around the two root calls follows the memory summary of 0xbaf40, whose file this lane may not
// edit.
// MiniMax S (11-20): no new form, no lower score (123): retail keeps the iterator entry in EBX and spills the raw mask byte to its own stack byte where ours keeps the normalised mask in BL and the entry in a stack slot, and the frame is 0x10 against retail's 0x14.
// M3 lane 15 r124 (H2M_FAST with 0x1b8c80, 0x1ba990, 0x1b9e70, all MATCH each run; control 123): the mask built in two
// steps through a byte reference (`byte &mask = specified; mask = flags; mask &= 0x20;`) 243 (867 B: frame 0x14 and the
// mask byte at +0x13 as retail, but the whole flags byte then holds BL across the root calls for the bit-6 test and the
// entry stays in memory); that with plain truth tests for both mask uses 244 (868 B); with the bit-6 test written as a
// shift and mask 243; the loop's element pointer declared const 123 (same code); the two-step mask with the decline test as
// an and/or chain 250 (873 B). Body unchanged.
// MiniMax H (11-20): no new form, no lower score (123): the flag bytes take AL and ECX where retail takes CL and EDX, the frame is 0x10 against retail's 0x14, and the default block sits before the final tests.
// MiniMax B (11-19): kept, 134 -> 123: the 0x20 mask compared against 0x20 (its only possible values) at both uses
// keeps the masked byte's magnitude, which is what retail's spill holds, and the build takes retail's exact 861
// bytes; what is left is the frame (0x10 here against retail's 0x14 - retail spills the masked byte to frame+0x03
// and this build keeps it in BL, so the tail's frame offsets stay four bytes low) and the head, where retail takes
// the actor index in EDX and reads the object table's data ahead of the actor's index arithmetic. Measured and
// reverted: the mask written at both uses with no local 244 (868 bytes, though it does give retail's 0x14 frame and
// the byte at frame+0x03, because the mask is then computed twice); the mask as a bool 241; the mask declared at
// function scope 123 with the same code; the mask compared with != 0 at the second use 134; the first root call's
// result in a local 241; `same` assigned in an if 141; the decline condition written without the ternary 235; the
// decline split into a nested if/else with the accept block twice 294. A permuter run over the body (540 s, 45 tries)
// found nothing below the kept 123 - its best was the baseline.
// byte and keeps the loop entry in EBX, saved after the early return; ours keeps the mask in BL and the entry in
// memory), and in the head retail takes the actor index in EDX and reads the object table's data ahead of the actor's
// index arithmetic. The tail from the seat-definition lookup on agrees but for frame offsets.
// MiniMax G (11-18): no new form, no lower score; the masked flags byte still lives in BL here
// while retail spills it to F+3 and keeps the loop entry in EBX, so the frame is still 0x10 against retail's 0x14, and
// the incoming actor index is still taken in ECX where retail keeps it in EDX; the split around the two root calls is
// decided by the memory summary of 0xbaf40, whose body is in src/unknown_0bad50.cpp: BLOCKED-BY 0xbaf40. Measured and
// reverted: the 0x20 mask test written at both uses with no local 244 (868 bytes); the mask as a bool 241 and as a short
// 253 (878 bytes); the mask declared at function scope 134; the two root calls compared the other way round 134; the
// same test written as an if with the two results in locals 241; one local holding the four true arguments, the seat
// test split in two and the flags or written as an assignment (together and one by one) 134 each; the permuter's only
// lower form (123) swaps joint_decline's two arguments, and the callee reads its first parameter as the actor index
// (retail puts the actor index in EAX at that call), so the swap is not kept.
// MiniMax I (11-16): no new form, no lower score (134): what still differs is the frame, 0x10 here against retail's
// 0x14 - retail spills the masked flags byte to the stack and keeps the loop entry in EBX where this build keeps the mask
// in BL and spills the entry - and the incoming actor index stays in ECX where retail keeps it in EDX; the memory summary
// of the root call 0xbaf40 decides that split and its body is in src/unknown_0bad50.cpp, which this lane may not edit:
// BLOCKED-BY 0xbaf40.
// MiniMax A (11-13): no new form, no lower score (134); what still differs: the frame is 0x10 here and 0x14 in
// retail (retail spills the 0x20 mask byte to the stack where this build keeps it in bl), the actor index stays in
// ecx where retail keeps it in edx, and retail keeps the iterator result in ebx and pushes it where this build keeps
// it in eax; the memory summary of 0xbaf40 (src/unknown_0bad50.cpp) decides the register split around the two calls
// in the loop: BLOCKED-BY 0xbaf40. The permuter's only lower form (122) swaps joint_decline's two arguments, and
// the callee reads its first parameter as the actor index (retail puts the actor index in EAX at that call), so the
// swap is not kept.
// MiniMax B (11-14): no new form, no lower score (134); the frame is still 0x10 against retail's 0x14 - retail
// spills the masked flags byte to a stack slot and keeps the loop entry in EBX, ours keeps the mask in BL and
// spills the entry - and ours still takes the incoming actor index in ECX and loads the tag table base late; the
// open cause is the memory summary of the root call 0xbaf40, whose file (src/unknown_0bad50.cpp) is on the avoid
// list, so this lane may not change it.
// MiniMax I (11-15): no new form, no lower score (134): retail keeps the loop entry in EBX and spills the masked flags
// byte to F+3, ours keeps the mask in BL and reloads the entry from F+0; the source order of the two is the same, so the
// frame difference (0x10 against 0x14) follows from that allocation alone, and no spelling of the mask moves it.
// MiniMax D (11-16): no new form, no lower score (134): the mask byte as a short gives 253 (it is then stored as a
// dword at F+0x18), so retail's 0x14 frame is reached only when the byte itself is spilled at F+3 - that is what
// keeps our mask in BL and our loop entry in memory where retail keeps the entry in EBX; no form of this body
// moves the byte out of BL.
// MiniMax R (11-15, at 134, was 134): no new form, no lower score; the frame is still 0x10 against retail's 0x14
// and retail still takes the object pool base in the prologue where this build reads it in the middle of the opening,
// and the lookup's memory summary belongs to 0xbaf40, whose body is in src/unknown_0bad50.cpp: BLOCKED-BY that file.
// Earlier head (134, was 134): 861 bytes as retail; frame 0x10 (retail 0x14): retail spills the 0x20 mask byte to
// F+3 and keeps the loop entry in EBX (home F+4, reloaded after the root calls), ours keeps the mask in BL
// and the entry in memory (one more reload before the joint index shifts the tail); retail also takes the
// object-header data in the prologue and reads the flags once above the slot-flag test.
// MiniMax C (11-10), at 132 (was 132): no lower score this round. The frame is still 0x10 against
// retail's 0x14, and the mask's home is the whole difference: retail keeps the 0x20 mask byte in the
// stack at F-0x13 and the loop entry in EBX, this build keeps the mask in BL and spills the entry, so
// every stack offset after it shifts by four. Fifteen forms of the mask and of the comparison were
// tried and none of them puts the mask in memory: the else arm re-reading the flags 244, the mask as
// a bool 241, the comparison as a ternary 228, the comparison inlined without the mask 250, a second
// mask assignment under an if 255, the mask as a dword 248, as an int 248, as a word 253, the
// comparison with an extra and 241, and the mask as an unsigned char, the comparison with a
// not-equal test, the comparison as a byte, a separate copy of the flags byte and the mask computed in
// two steps at 132 each. Four more shapes of the same value were measured since: the same value under
// an if 240, the same value as a ternary 228, the decline test as a separate boolean local 132 and the
// same value under an if with braces 240; the frame stays 0x10 and the mask stays in BL in all of them.
// MiniMax C (11-10), at 132 (was 133): the joint index is held in a dword and the second test against NONE
// compares it as a signed value, which is the pair that lowers the score (the dword alone and the cast alone
// each score 133); the frame is still 0x10 against retail's 0x14, retail still spills the 0x20 mask byte to
// F+3 and keeps the loop entry in EBX where ours keeps the mask in BL and the entry in memory, and retail
// still takes the object table base in the prologue, into ESI, where ours loads it into EAX after the actor
// index math.
// MiniMax C (11-10), at 133 (was 134): the element index is stored before the slot flag, which pairs the
// two stores the way retail orders them; the frame is still 0x10 against retail's 0x14, retail still spills
// the 0x20 mask byte to F+3 and keeps the loop entry in EBX where ours keeps the mask in BL and the entry in
// memory, and retail still takes the object table base in the prologue, into ESI, where ours loads it into
// EAX after the actor index math.
// MiniMax C (11-10), at 134 (was 134): the iterator loop is the for form of the matched sibling
// 0x1b4680, which gives the same score and the exact length of 861 bytes, with the first difference at
// +0x2 (the frame) instead of +0x4; retail still spills the 0x20 mask byte to F+3 and keeps the loop entry
// in EBX where ours keeps the mask in BL and the entry in memory.
// MiniMax I (11-08): no new form, no lower score (134).
// MiniMax C (11-06): no new form, no lower score; the frame is still 0x10 against retail's 0x14,
// retail still spills the 0x20 mask byte to F+3 and keeps the loop entry in EBX (home F+4, reloaded
// after the root calls) where ours keeps the mask in BL and the entry in memory, and retail still
// takes the object-header data in the prologue and reads the flags once above the slot-flag test;
// the mask read once before the loop scores 136, so the mask is read per iteration as it was.
// Earlier first line (round 103 unchanged): 861 bytes as retail; frame 0x10 (retail 0x14): retail spills the 0x20 mask byte to
// Earlier at 134 (was 134; round 103 unchanged): 861 bytes as retail; frame 0x10 (retail 0x14): retail spills the 0x20 mask byte to
// F+3 and keeps the loop entry in EBX (home F+4, reloaded after the root calls), ours keeps the mask in BL
// and the entry in memory (one more reload before the joint index shifts the tail); retail also takes the
// object-header data in the prologue and reads the flags once above the slot-flag test.
// MiniMax G (11-05): the element index, the flags and the same-object result read as wider or narrower types give 134/134/244/248/253, and the mask as a bool 241; retail's EBX entry and spilled mask byte against our BL mask and memory entry, and the frame 0x10 against 0x14, stay unmatched; retail loads the object-table global at +0x06 where ours loads it at +0x0f, and its decline block falls through into the loop latch where ours jumps to a latch at the end of the body, but the header lookup written out is the same code, a nested actor_get gives 230 and an explicit continue in the decline path is the same code; no new form, no lower score.
// Before round 62: the frame 0x14 agrees; retail takes the object-header data before scaling
// the actor (actor index in EDX, ours ECX), keeps the loop entry in EBX (spilled at F+4), spills the
// 0x20 mask byte to F+3 and re-reads the flags for the 0x40 test; ours keeps the entry in memory
// (iterator struct member) and the flags or the mask in BL. Earlier headers, merged: the frame 0x14
// still agrees; the object-header data is still acquired after the actor is scaled where retail
// takes it before, and the eligibility mask, the entry and the result keep their homes; unchanged
// that round (198); this round's trials in this file found no lower form of that order (198);
// frame 0x14 agrees; early object-header acquisition, incoming actor, mask/entry/result carriers
// and reusable homes remain (198).
// Earlier: frame 0x14 agrees; incoming actor ECX/EDX, early object-header
// acquisition, selection-mask storage and iterator/result homes differ.
// Earlier slot-data form 198; raw-mask and independent iterator variants 202/207;
// Result-first 190; explicit same-object result 230; cleanup result 258.
// Complete byte flags with/without slot data 249/249; raw word/dword mask 257/252;
// branch-assigned decline with byte/word/dword 249/257/252, with slot data 249.
// Original body restored.
// frame 0x14 agrees; early object-header acquisition,
// selection-mask, entry/result and reusable frame homes still differ.
// Round 172: data-member with header/actor/both observations 198/263/263;
// actor/header observations alone 263/198; single cleanup-result join 258;
// full-width same result 201; full-width specified with data/actor 288.
// Original body, iterator record and every type restored.
// the 0x14 frame agrees; retail acquires object-header data before
// scaling the actor, ours loads it later. The eligibility mask, entry/result
// carriers and reusable stack homes still differ.
// Typed slot payload 198; payload/native parent field 198; payload/raw mask 207, with parent 207;
// payload/separate entry and iterator 202, with parent 202; separate entry/raw mask 212, all 212.
// Round 270: positive admission with bool/long/byte carriers 194/194/194;
// slot data member plus positive admission 194; long request code 198;
// default-owned request code 215; positive admission with long code 194;
// positive admission, data member and default-owned code 211. Original restored.
// Round 272: native header getter and parent field with payload/iterator/result
// lifetime subsets 198/198/202/202/198/198/202/202. Original body and types restored.
// Round 187: consistent selection-field observations with member payload, result/iterator names
// and combinations, eight at 249 (frame 0x18, 874 bytes); actual iterator aggregate construction
// with member payload, ordinary returned-entry for loop, byte bit fields or all three, five at 260
// (885 bytes). Indexed member-data form tried first on both new graphs; original body/types restored.
// Round 3 (lane 18): the two radii stored and read through the selection (retail's [ebp+0xc]/[ebp+0x10];
// 0x1ba5c0 reads them at selection - 0x1c + 0x28) give retail's tail: joint index in EBX, the slot reread
// from its argument, `mov eax, ebx` at the exit, 861 bytes, but frame 0x10: 239. With a separate entry and
// byte mask 238, the mask at function scope 238; positive admission (retail's decline-first block order)
// 240, with a found-entry pointer after the loop 240, entry or mask declared first 240/240; the 0x20 test
// written at both uses with no local 241 (frame 0x14 and the masked byte spilled to [esp+0x13] as retail,
// but the flags byte then stays in BL for the 0x40 test), 0x40 as a shifted bit 241, 0x40 through the slot
// view 229, both 0x20 tests through the slot view 238. Separate entry and byte mask alone 212. Open: the
// mask spilled while the entry pointer takes EBX (ours keeps the mask or flags in BL and the entry in memory).
// Round 203: one/two named root results with native/original payload and
// normalized/raw selection mask 235/235/235/235/234/234/234/234. The indexed
// payload form was first on each graph; controls survive. All are exact-match-
// only call-result/assigned-flag forms; original body and layouts restored.
// Round 22 (lane 13; scores positional, "al" = a difflib-aligned count, baseline al 91): the radii
// read/stored through the selection (struct grown to +0x14), a plain entry local and the 0x20 test
// at both uses 237 (861 bytes, al 82, retail's F+3/F+4/F+8 homes); plus the 0x40 test through the
// slot view 225 (frame 0x10, mask in BL); bit 6 as a bitfield 237; for-loop iterator 237; the
// fallback lookup in its own local then assigned (0x1bead0's form) 239 (al 75, retail's double NONE
// test); a bool specified in the found block 246; a byte flags local there 237 (al 73); the 0x29
// set as bitfield stores 239; the default object index stored through the slot view 239 (al 72:
// flags re-read after it and hoisted above the slot-flag branch, as retail); positive admission 237
// (861, al 64: retail's decline-after-0x40 layout); one 0x1fb7e0 call per seat type 240 (al 58: no
// sbb select, retail's tail-merged call); the 0x29 set after the radii 240 (al 56); a byte mask
// local 230 (al 77: 0x40 test from memory as retail, but the mask then takes BL); that local before
// the element 242, an assigned-if `same` 245, the negative decline test 230; element or iterator
// declared earlier 240/240; the original loop with the new tail 244. The al-56 form (all of the
// above but the byte local) leaves the loop's entry in memory and the prologue order.
// Round 37 (lane 1, fast; "al" = difflib-aligned count, 121 for the original on this metric): the
// selection grown to 0x14 with the radii at +0xc/+0x10, plain iterator and entry locals and the 0x20
// test at both uses 237 (861 bytes, al 109); plus positive admission 241 (al 95); plus 0x1bead0's
// fallback local assigned after its test 238 (al 80, retail's double NONE test); plus the default arm's
// stores in retail's order (radius, seat, radius, flags) 239 (al 74); plus the default object index
// stored through the slot state 237 (al 68); plus one 0x1fb7e0 call per seat type 240 (865 bytes, al
// 61); plus a byte mask local 230 (frame 0x10, mask in BL, al 85), with a named element index 230; the
// sibling's `for` loop 240 (al 61); the 0x40 test as `(flags >> 6) & 1` 240. Open: retail keeps the
// loop entry in EBX (home F+4) and re-reads the flags for the 0x40 test; ours keeps the flags (or the
// byte mask) in BL and the entry in memory, entering the loop by a jump past a reload, which shifts
// every later instruction by two.
// Round 109 (lane 6, fast): the matched 0x1bead0's loop (a plain slot-entry iterator and a for loop over
// the returned entry) 202; the joint index declared first 198 (same); the slot/selection pointers before
// the actor 201; the radii through the selection 239 (861 bytes, frame 0x10), with that loop 239, plus
// `byte specified = flags & 0x20` (retail's masked byte, spilled to F+3) 238.
// Round 45 (lane 10, fast): 1..16 unused locals at the top 198 each (no numbering ties); the unit test through
// `unit->parent_index` 198 (same code), with object_get written in the test and no unit local 198 (same code);
// the slot/selection pointers after the early return 261 (877 bytes), with the inline test 261; the slot/selection
// pointers before the actor with the inline test 201. Retail re-reads g_4e0300 at the later lookups, so a named
// header-table local for all three lookups would differ there; the FORMS-slot-data-block form is the
// "typed slot payload 198" above (no change).
// Round 217: Mirrored read-only root equality with member/original payload and bool/byte/word/long
// comparison-result domains: 198/198/198/198/202/202/201/201. Original equality, payload and carriers restored.
// Round 62 (fast, confirmed plain): plain iterator and entry locals, a byte mask, 0x1bead0's fallback
// element local assigned after its test and the radii through the selection (s_seat_selection grown to
// +0x14, as 0x1ba5c0 also reads them) 156 (kept); one 0x1fb7e0 call per seat type 135 (kept, retail's
// branchy constants into one call, no sbb); the radii stored in the default arm before/after the flags
// 135/134 (original order kept). On that: positive admission 135 (aligned 93); default stores in retail's
// order 133; default object index through the slot state 229; both of the first two 133; no mask local
// 245 (868 bytes), with positive admission 241 (864 bytes, frame 0x14 but the flags byte in BL); `same`
// as if/else 141/223; the mask or entry declared at the top, entry declared in the while 135 each;
// `!same && specified` 228; a char mask 135; mask before the element 238; for loop 135. Diagnostic: the
// root calls to an unresolved stand-in leave the mask in BL (135), so 0xbaf40's summary is not the cause.
// Round 116 (lane 8, fast): the found entry's index read after the loop 134 (same code); the mask declared before
// the element 240 (862 bytes); `const byte` mask 134; first entry fetched before the loop with the step at its bottom
// 134; diagnostic `long` mask 248 (873 bytes: the mask leaves BL but the CSE'd flags byte takes it; the entry stays in
// memory). The entry loses EBX to every byte candidate.
// Round 51 (lane 10, fast; control 134): the decline decided in an if/else into a named bool 134; the decline
// test negated with the join attempt first and the decline in the else 134; the decline arm ending in `continue`
// 134; entry/element/specified renamed (slot_entry, joint, has_object: same-size slots sort by name) 134; the
// joint index declared first 134 (all the same code). Retail's frame is mask byte F+3, entry home F+4, actor F+8,
// iterator F+0xc; ours has entry F+0, actor F+4, iterator F+8 (same order) with the mask in BL, so the open
// difference is the callee-saved choice (retail gives EBX to the entry), not slot order.
// Round 20 (lane 17, fast): the element index read once into a local and reused for the joint index at
// the break 244; a plain break with `if (entry != NULL) joint_index = entry->unknown4;` after the loop
// 134 (same code); the iterator's actor index stored before the unit test 139; the iterator declared
// first 134 (same code); diagnostic (reverted): the unit's lookup written in place with the header table
// as the subscript base 134 (same code, so the head's early header load is not evaluation order).
// Round 39 (m3 lane 14, fast): the FORMS-slot-data-block form (the state read through `slot->unknownc` as a data
// struct with offsets 0xc lower, its bool and the +0x24 short through it) 134 (same code), declared between the
// actor and the unit 134; the iterator declared at the top 134; joint_index and entry declared at the top 134; the
// decline test as an if/else-assigned bool 134 (same code); the fallback assigned straight to joint_index (no
// element local) 233. In retail EDI keeps the actor through the loop
// untouched and EBX takes the entry (spilled at F+4, briefly the first 0xbaf40 result); ours gives BL the mask and
// uses EDI for that result, reloading the actor.
// Round 20 (lane 17, fast): the element index read once into a local and reused for the joint index at
// the break 244; a plain break with `if (entry != NULL) joint_index = entry->unknown4;` after the loop
// 134 (same code); the iterator's actor index stored before the unit test 139; the iterator declared
// first 134 (same code); diagnostic (reverted): the unit's lookup written in place with the header table
// as the subscript base 134 (same code, so the head's early header load is not evaluation order).
// Round 54 (m3 lane 11, fast; "al" = difflib-aligned, base al 109): `same` from `(selection->flags & 0x20)` with
// the byte mask declared after it 244 (868 bytes, al 90: frame 0x14, retail's F+3 mask spill and F+4/F+8/F+0xc
// homes, but the CSE'd flags byte takes BL for the 0x40 test); the mask first but unused in `same` 244 (al 90);
// the decline test reading the flags 244 (al 90); the first with the 0x40 test through `state->flags` 234 (al 93,
// mask back in BL), as `(selection->flags >> 6) & 1` 244 (al 90); no mask local, 0x40 through the slot 234.
// Round 56 (m3 lane 10, fast): `bool specified = (flags & 0x20) != 0` 241 (863 bytes); `long` or `dword` specified 248
// (873 bytes); `same` testing the field with the mask local only in the decline 244 (868 bytes), the reverse 244; `byte
// const` or `unsigned char` specified 134 (same code); no mask local (0x20 at both uses) 244 (868 bytes: frame 0x14 and
// the masked byte at [esp+0x13] as retail, but the flags byte is CSE'd into BL for the 0x40 test and the entry stays in
// memory), with the 0x40 test through a bit-6 bitfield 244, through the slot view 234 (865 bytes); the mask local with
// the 0x40 test through the slot view 235 (866 bytes), through a bit-6 bitfield 134 (same code).
// Round 513: Complete per-iteration flags captured as byte/word/dword, loop/function
// carriers, with typed member payload first and on the outer dword graph:
// 134/134/235/233/134/235/233/233. Original body and data declarations restored.
// Round 462: fallback-failure guard, absent-selection guard, both, both with common
// cleanup-result exit, each with native/original slot payload: 232/232/138/138/232/232/237/237.
// Original payload and exits restored; frame, mask spill and entry/root carriers remain.
// Round 318: One actual element receiver shared by search and completion, crossed with outer
// same/raw-mask declarations: native payload first, complete graph, element, same,
// element+same, element+mask, same+mask, complete graph at entry, eight at 134.
// Original observations and complete body restored; mask spill and entry/root carriers still
// differ.
// Round 465: admission field captured before the root calls, bool/byte/short/long,
// each with native/original payload: 225/225/225/225/214/214/225/225.
// Original field observation restored; frame, mask spill and entry/root homes remain.
// Round 237: Complete compatibility/incompatibility bool, native/original payload, 247/247/236/236;
// compatible per-use mask bool/long, native/original payload, 260/260/265/265. Per-use forms
// recover frame 0x14 and mask +0x13, but the whole flags byte occupies BL and entry stays stacked.
// Native member payload paired with each graph; original payload, masks, tests and full body restored.
// AC468: Complemented specified/root predicate in bool/byte/short/long, each with native/original
// slot-member payload first: 136/136/136/136/139/139/138/138. Original predicate and payload restored;
// frame 0x10 versus 0x14, raw-mask spill and entry/root carriers remain.
// Y538: Saved-mask complement alone in bool/byte/short/long, each with native/original
// member payload, 245/245/245/245/265/265/254/254. All restored; frame, raw-mask spill
// and entry/root carriers remain. The actual 0x34-byte member payload is neutral in every pair.
// AC489: Separate distance/seat validation guards and negative special admission, seven
// subsets, plus native slot-member payload on the complete graph: eight at 134. Original
// body restored; frame, mask spill and entry/root carriers remain.
// Round 142 (fast; aligned count in brackets, control 134 [109]): retail's decline arm sits above the shared next call and the accept arm
// below it: the predicate inverted or written positively in an if/else gives that layout, 134 [97] (not kept: the count does not move while
// the frame and EBX differ); positive with `continue` 134 [97]; `continue` on decline, a decline bool, one goto form, and the for-loop on the
// original predicate 134 [109] each. On the positive form: unit read directly or a parent local, entry declared first 134 [97] each; same in
// if/else 245 [104]; bool mask 240 [94]; mask declared first 242 [95]; mask at function scope, char mask 134 [97]; long mask 248 at 873 [81]
// (frame 0x14, but the whole flags byte takes BL); element index in a two-use local 252 at 845 [90]. EBX goes to the mask where retail gives it
// to the entry, which leaves the entry on the stack and the mask out of its +0x13 slot.
// The slot data-block form (selection through slot->unknownc) 134 [109]; a whole data struct 140 [109], with the positive predicate 141 [97]:
// retail folds +0xc into its reads through the slot here, so that form does not apply.
// Round 132: stable current-entry pointer/reference/field pointer 134 each; nested actor lookup
// for the unit 230; existing object-header getter 134; same-root byte/short/long results
// 134/140/139 (864/863 bytes for the wider two). Original body restored.
// Round 47 (lane 15, fast, base 134): no mask local, flags temp at F+3 as retail but the flags byte in BL, 244 (868 bytes); with the
// found index read after the loop 244; 0x40 through a second selection cast 234 (865); 0x40 as a shift 244; both bits as `& 0x60` 245
// (871); `same` as false default plus if 239 (865). 0xbaf40 is pure, so the flags load stays common across its calls.
// Round 132: stable current-entry pointer/reference/field pointer 134 each; nested actor lookup
// for the unit 230; existing object-header getter 134; same-root byte/short/long results
// 134/140/139 (864/863 bytes for the wider two). Original body restored.
// AC506: Concrete-slot/untyped/byte/header callback pointer formals, each paired
// with indexed native member payload first and original payload: eight at 134.
// NOT kept: alias contracts do not recover the mask spill or EBX entry; original
// callback definition/declaration, payload and complete body restored.
// Round 130 (m3 lane 8, fast): retail duplicates the loop's next-entry call into the decline path and tests the
// 0x40 bit with a fall-through decline. The decline test as `(u && !bit40) || (!same && (u || specified))` 234
// (862 B), its two halves swapped 237, the ternary negated with arms swapped 231 (862 B); a flags byte local
// read before the slot-bool test for both arms' 0x20 tests 141; the entry declared in the while condition 134
// (same code).
// Y561: Read-only actor/unit/loop-candidate/all receiver contracts,
// each through member/original payload, eight at 134. Original mutable
// receivers and payload restored; mask spill and EBX entry remain.
// AC506: Concrete-slot/untyped/byte/header callback pointer formals, each paired
// with indexed native member payload first and original payload: eight at 134.
// NOT kept: alias contracts do not recover the mask spill or EBX entry; original
// callback definition/declaration, payload and complete body restored.
// AC511: Actual search-only/search-and-fallback iterator scopes, original/readonly
// current-entry receivers, native/original slot-member payload first in each pair:
// eight at 134. NOT kept: frame 0x10, raw-mask spill and EBX entry remain; original
// scopes, receivers, payload and complete body restored.
// AC513: Actual nested selection member, native payload/full slot 134/134;
// direct nested-member observations full/payload 189/238; native member with positive
// admission 134, early declaration 137, late full/payload receiver 233/233.
// NOT kept: no exact match or qualifying gain; original types, payload and body restored.
// AC516: Complete raw matching identity mask across root calls, byte/word/dword/long,
// native slot-member payload first in each pair: 139/139/251/251/248/248/248/248.
// NOT kept: assigned mask does not match; original Boolean, payload and complete body restored.
// AC518: Actual join-call result bool/byte/short/long, each with native member
// payload first and whole-slot payload second: 158/134/158/134/158/134/158/134.
// NOT kept: one-use admission result unmatched; original body and types restored.
// AC523: Progressive same-root result initialized from canonical specified,
// then replaced by the gated equality, bool/byte/short/long with member/full
// payload pairs: 225/225/225/225/296/296/295/295. NOT kept: result residence
// unmatched; original mask, equality, payload types and complete body restored.
// AC525: Post-validation transport-admission bool/byte/short/long results,
// native slot-member/full-slot pairs, eight at 134. NOT kept: result residence
// unmatched; original payload, masks, roots and full body restored; mask/entry homes remain.
// AC527: Post-search reservation observation as bool/byte/short/long, native member/full-slot
// payload pairs, eight at 134. NOT kept: one-use result residence unmatched; original types,
// observation, raw mask, root short circuit and complete body restored; mask/entry homes remain.
// AC547: Existing root/iterator/accept-decline/all ordinary-inline declaration
// policies, native member payload first in each pair: eight at 134. NOT kept:
// no frame/mask/entry recovery; original declarations, payload and body restored.
// AC549: Selected handle absent throughout search, conditional/exhaustive/default
// post-search producers, then conditional with direct fallback; native member/full-slot pairs:
// 134/134/134/134/235/235/233/233. NOT kept: no frame/mask/entry recovery;
// original handle lifetime, fallback, payload and complete body restored.
// M3 lane 4 r164 (fast; aligned count in brackets, control 134 [84]): EBX holds the joint index after the loop in both builds, and in
// the loop the byte mask (only BL can hold it across the calls) takes it where retail gives it to the entry. Positive predicate 134
// [83]; the element looked up again through the entry in the predicate 254 (874 B), in the root compare 243 (862 B), in both 254; the
// predicate re-lookup with the positive predicate 250 (874 B), with both 250. Volatile mask (diagnostic, reverted) 254 (879 B): frame
// 0x14 and the mask at +0x13, but the flags read is then shared and BL holds it, so retail's spilled mask is not a volatile's shape.
// Round 150 (m3 lane 5, fast; m = masked aligned, control m29): mask as byte, bool, long const ref 134, 241 (863), 248 (873); positive predicate 134 m24; on it same as const ref 134,
// element or index const ref 134, same inside a do-while(false) 246 (872) m20 (frame 0x14, same at +0x13), nested if or named roots 245 m29, roots through a ternary 250 m37, for-form
// iterator 134 m24; flags local ahead of the slot test 141, with positive 142 m25. No mask local, positive: 240 (864) m18 (masked byte at +0x13 as retail, but the flags byte takes BL
// for `test bl, 0x40`); the 0x40 test through a word, dword, short read 138, 135, 138, a slot-offset byte 230 m21 (the masked value takes BL), a shift or bool conversion 240.
// Diagnostics, reverted: one more read of the entry or the mask 263, 254 (mask keeps BL); a compiler barrier after the two root calls on the mask form 134, no mask 230 m26, volatile
// mask 247 m17: that last gives retail's EBX entry with `mov ebx, eax` for the first root, so the difference is which byte value holds BL. 0xbaf40's memory summary as a cause is
// untested, its file was held this round.
// T58: Actual iterator aggregate/reference-tuple/value/library construction, native member/full-slot payload pairs:
// 134/134/259/259/256/256/256/256. NOT kept: no eligible match or gain; complete original source restored.
// Mask spill, EBX entry and actor/root homes remain.
// N398: Actual slot/state/header/byte callback reference formals, each with indexed member/full-slot payload 134/134/134/134/134/134/134/134.
// NOT kept: no byte equality or eligible native-shape gain; original complete body restored.
// Round 92 (m3 lane 16, fast): `same` as a ternary with a false arm 223; the entry as a pointer to const 134; the mask
// as a byte cast of the masked flags 134; the decline ternary negated with its arms swapped 231 (862 B); `specified != 0`
// in `same` 134. Register-blind aligned difference 49 of 247: the prologue object-table load, the loop (decline path with
// its own next-entry call, mask spill, EBX entry) and the default arm (flags re-read after the object-index store and the
// 0x20 load hoisted above the slot-bool test) are three separate blocks.
// Lane 11 round 80 (fast; al/m = difflib-aligned and register-masked aligned counts, this body al 109 m 49; the positive
// predicate 134 al 97 m 36). On the positive predicate: bit 5 through a byte bitfield at both uses with no mask local and a
// plain 0x40 mask 240 (861 bytes, frame 0x10, the bit value in BL, the 0x40 test re-read from memory as retail); bits 5 and 6
// both through the bitfield 240; the flags through a `byte const *` field pointer with no mask local 240 (864 bytes, frame
// 0x14, m 28), with the byte mask local 134 (same code); the mask local set from the bitfield as `? 0x20 : 0` 134 (same
// code); `same` from the bitfield with the plain mask in the decline 136, the reverse 136; no mask local with plain masks
// 240 (864 bytes, m 28). Predicates with one shared same-object test, with / without the mask local: `u && !bit40 || (u ||
// specified) && !same` 234 (862) / 244 (870); two decline ifs ending in `continue` 255 (880) / 269 (888); an if / else-if
// chain 255 / 269 (same code); positive `(!u || bit40) && (!(u || specified) || same)` 165 (883) / 265 (891); `u && !bit40
// || !same && (specified || u)` 244 (870); a nested ternary `(u ? !bit40 : !specified) ? u : !same` 268 (886) / 251 (873);
// m 44-59 for all of these. On the no-mask-local positive form: a header-table local for the unit lookup 240 (same code),
// the unit lookup nested in the actor lookup 245 (m 41), no unit local 240 (same code); a flags byte local above the slot
// bool test in the found block 238 (862 bytes, m 27), with the slot bool named too 238, a bool `specified` there 247 (m 33);
// with the mask local, that flags local 142, the header-table local 134. All restored.
// Round 103 (m3 lane 16, fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all matched): `same` started false and set by an
// `if (specified)` 241; the element as a pointer to const 134 and the selection as a const pointer 134 (both the same code).
// Diagnostics (reverted): the two root calls through the matched pure reader 0x1b8c80 136 (aligned 86, register-masked 50,
// against this body's 84/49), through 0x1b8d40 380 (973 bytes, it inlines). 0xbaf40's own memory summary stays untested:
// its file is held this round. The slot data-block form (state through `slot->unknownc`) is round 39's 134 (same code).
// Also: `joint_index` declared at the top of the function 134 and the entry declared in the while condition 134 (both the same code).
// Round 103 (m3 lane 9, fast): no unit pointer (the field test on object_get directly) 134 (same code); the mask before the element
// lookup 240 (862 bytes); the positive ternary `unknown86 ? (flags & 0x40) && same : !specified || same` with the accept call
// inside and the decline in the else 134 (aligned 97), with `continue` after a failed accept 134; `joint_index` declared before
// the iterator 134 (same code). Retail's loop never touches EDI (the actor stays there) and gives root 1 EBX, reloading the entry
// from F+4 after the root calls; ours gives root 1 EDI and reloads the actor. The 0xbaf40 summary lead needs a body change in
// src/unknown_0bad50.cpp, on this round's avoid list. Also: the state and selection pointers declared before the actor 137; the
// decline written `unknown86 ? !same || !(flags & 0x40) : !same && specified` 231 (862 bytes); the actor fetched again after
// the loop (diagnostic, frees EDI in the loop) 261 (878 bytes).
// Round 69 (m3 lane 15, fast): the iterator's invitation index in a short local passed to both the decline and the
// join call (0x1b6120's idiom) 134 (same code); the default arm's `|= 0x29` through the slot state's flags 202 (873 B);
// positive admission with the default object index through the slot state and the default stores in retail's order
// (object, near radius, seat, far radius, flags) 230 (861 B, loop unchanged); 0x1b6120's whole-reference copy
// (`*(long *)&iterator.reference` in a local) for both calls 134 (same code). No other untried natural form is left for
// the EBX choice (entry in retail, mask here).
// MiniMax H (11-11): no new form, no lower score (134); the body is unchanged, because retail still gives EBX to
// the loop entry and spills the mask byte where ours keeps the mask in BL and the frame is 0x10 against retail's
// 0x14, and the remaining lever is 0xbaf40's memory summary in src/unknown_0bad50.cpp, which this lane may not
// edit.
// MiniMax R (11-10): no new form, no lower score (134): the frame is 0x10 against retail's 0x14, and retail
// spills the mask byte and keeps the loop entry in EBX.
// M3 lane 9 r110: no new form. The FORMS slot data-block form is round 39's 134 (same code); `unit->parent_index` is
// listed (same code). 0xbaf40's memory summary is still untested (src/unknown_0bad50.cpp is on this round's avoid list
// again), and the opaque-callee diagnostic above (root calls to an unresolved stand-in, 135, mask still in BL) speaks
// against it. The open cause is the callee-saved choice: retail gives EBX to the loop entry and spills the mask; the
// note lists the mask types, mask placements, entry/index locals, loop spellings, decline spellings and names.
// M3 lane 3 r231 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all matched). Retail also lays the loop out differently: the
// decline block follows the unknown86 test and falls into the next-entry call, with the unknown86-clear tests, the accept call
// and the success block after it; ours puts the unknown86-clear tests first and the decline block jumps to the next-entry call,
// which follows the accept call. Re-measured listed forms only: the plain break with `if (entry)` after the loop 134 (same code)
// and the element index named for the lookup and the joint index 244 (round 20's), the decline condition negated with the
// accept test as the then-arm 134 (same code, lane 9 r103's positive ternary), the fallback assigned straight to the joint
// index 233 (round 39's), the loop as a `for` 134 (MiniMax C's). The slot data-block form is round 39's 134 (same code). No
// untried natural form is left in this body: the remaining lever is 0xbaf40's memory summary, and its file
// (src/unknown_0bad50.cpp) is on this round's avoid list again.
// Round 170 (m3 lane 6, fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all matched; masked = register-masked aligned count,
// 75 for this body): retail has one next-entry call in the loop (0x1ba17a); its decline block falls into it and the failed
// accept jumps back to it (round 130's "duplicated" call is block placement). Forms: the mask read through the slot view
// (`state->flags & 0x20`) 244 (866 B); the seat index after the 0x26c test read through the top's unit pointer 249 (frame 0x14,
// masked 66, but the early return gets its own epilogue and the mask stays in BL); the 0x26c compare's operands swapped 134
// (two lines differ); the iterator's reference fields stored unknown0 first 134 (two lines differ); the found block's bit-6
// store ahead of the object store 229. Same code as this body: the unknown86 arm as `!((flags & 0x40) && same)`, the entry
// initialised to NULL, `specified != 0` in `same`, the 0xc byte as a typed `bool` member of the slot state, bit 6 as
// `(flags & 0x40) != 0` at the store and the 0x1ba990 argument, the 0x2676d0/0x1e2030 test negated with its arms swapped.
// Re-measured: the slot/selection pointers after the early return 233 (round 45's 261 on an older body).
// MiniMax A (11-11, second pass): no new form, no lower score (134); the frame is still 0x10 against retail's 0x14, and the difference
// is still the registers: ours keeps the incoming actor index in ECX and spills it to its own slot, keeps the seat flags byte in BL and
// stores the iterator's result to the stack, where retail keeps the actor index in EDX and writes it straight into the iterator record,
// pushes EBX before the call and keeps the result there, and spills the flags byte to the stack; the actor array base, the scaled index
// and the tag table global therefore land in different registers (retail EBP, EDI and ESI, ours ECX, EBP and EDX).
// MiniMax A (11-11): no new form, no lower score (134); our build keeps the incoming actor index in EBX for the whole body and saves it in the prologue, where retail keeps it in EDX only until the iterator record is filled and reloads it from its stack slot for each later call, so the actor array base, the scaled index and the tag table global land in different registers (retail EBP, EDI and ESI, ours ECX, EBP and EDX) and the frame slots of the stored actor pointer differ.
// m3 lane 10 r99 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all matched): the decline's 0x20 test re-read from the
// flags with the mask local used only by `same` 244 (868 B); the element index stored before the slot flag together with a
// dword joint index compared as signed (MiniMax C's 133 and 132 forms combined) 132, two points and both steering, not kept;
// `joint_index == NONE &&` in the while condition with no break 256 (874 B); the tail without gotos (one success bool, the
// cleanup and `return NONE` in an `if (!success)`) 201; the root compare's operands swapped (selection's root first) 134.
// Round 240 (m3 lane 3, fast): the seat block typed as the tag array (with 0x1b9200) 134; the body after the parent test
// wrapped in `if (parent == NONE) { ... return joint_index; } return NONE;` with the joint index declared first 134; the
// iterator's actor index stored after both reference fields 134, the three stores fully reversed 134, the actor index
// between the reference fields 134. Diagnostics (reverted): 1..8 unused locals at the top 134 each (no numbering phase);
// the two root calls to an undefined stand-in: with the mask local 134 (mask still in BL), with no mask local 229 (the
// entry then takes EBX with its F+4 home and the reload after the roots as retail, but the flags byte is re-read for
// both tests and nothing lands at F+3), against 244 for no mask local with the real roots.
// MiniMax D (11-14): no new form, no lower score (134): the frame is still 0x10 against retail's 0x14 - retail spills the masked flags byte to a stack slot and keeps the loop entry in EBX, ours keeps the mask in BL and spills the entry - and ours still takes the incoming actor index in ECX and loads the tag table base late.
// b8K (11-17) walk against retail, fast build on r836: no logic, offset, constant, callee or argument difference found
// (score 134 unchanged). Walked: early return on the unit's +0x14 (0x1ba0d9/0x1ba0df); the loop's mask at 0x1ba133 and
// both root calls, element's first (0x1ba13b/0x1ba145); decline iff unknown86 ? !(flags & 0x40) || !same : specified
// && !same (0x1ba15e/0x1ba162/0x1ba193/0x1ba18b); accept result then entry->unknown4 against NONE (0x1ba1ad); fallback
// 0x26e940 with the actor in EBX (0x1ba1b9), its two stores at 0x1ba1c7; the default arm 11.0f (0x45e568, near) and
// 14.0f (0x45e564, far) at 0x1ba260/0x1ba273; the 0x20/NONE/NONE gate (0x1ba28b-0x1ba2a3); 0x1ba990 with the actor in
// ECX, near radius in XMM5 and the far radius pushed (0x1ba2cb); 0x2676d0 && 0x1e2030 (0x1ba2da/0x1ba2e5); 0x1b9e70
// (0x1ba307); the seat flag tests and codes 0x65/0x67/0x68 (0x1ba36e on); failed tail (0x1ba3d2/0x1ba3d7). No float
// compare, so no NaN direction. The reference reaches 0x26ed40/0x26ecc0 as one dword (0x1ba168, 0x1ba19f) and ours
// compiles to the same load. Changed: the early unit test is now `unit->parent_index` (this file's field, used at 1096
// and 1406), same code 134. Open, scheduling only: retail re-reads the flags at 0x1ba26b after the object-index store
// where ours reuses the earlier load (the slot-view store forms are listed above); the allocation and frame difference
// stay as listed.
// M3 lane 1 r119 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all MATCH; control 134, aligned 109, register and slot
// masked 49; the tail from the seat-definition lookup on already agrees but for frame offsets). The head differs too:
// retail takes the actor index in EDX and reads the object table's data into ESI ahead of the actor's index
// arithmetic, ours takes it in ECX and reads the table after the unit index is formed. The unit through
// object_header_get(...)->object 134 (same code); the unit's index named first 134 (same code); the unit looked up
// after the slot views 134 (same code); the object table read into a local ahead of the actor (diagnostic) 134 (same
// code); the early test straight on the lookup 134 and the slot views ahead of the lookups 137 re-measured. In the
// loop: the two roots named inside `if (specified)` with `same` started false 241; `same` by a conditional expression
// 223; the selection's root called first 134 (same code). The FORMS slot data-block form is round 39's 134 (same code).
// Nothing kept. Open as before: retail gives EBX to the loop entry (saved after the early return), spills the mask
// byte and frames 0x14.
// M3 lane 4 r218 (fast with 0x1b8c80/0x1ba990/0x1b9e70, all matched; control 134): the state and selection pointers
// formed after the parent test 233, the selection alone after it 233; joint_index declared at the top 134 and ahead of the
// iterator 134 (same code); the +0xc slot flag read through the state view's byte 134 (same code). Body unchanged.
// M3 lane 15 r107 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all MATCH; control 134): the mask declared ahead of the
// loop and assigned in it 134; the iterator declared above the early return 134; the accept arm as a bare `break` with
// `if (entry) joint_index = entry->unknown4;` after the loop 134 (threaded back into the accept arm); the decline test
// negated with the accept call first and the decline in the else 134 (all the same code); the decline as `u && (!bit40 ||
// !same) || !u && specified && !same` 240 (866 B); re-measured: the element's root named inside `if (specified)` 241.
// Retail lays the decline block and the iterator step right after the bit-0x40 test; ours keeps the tests together.
// M3 lane 11 r131 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70/0x1ba5c0, all MATCH; control 123, aligned 82, register
// and slot masked 28; the accept-first predicate with a plain non-zero mask re-measured 134, aligned 83, masked 24). Aim:
// a mask that lives in memory without being a register candidate, which is what retail's frame shows. On the accept-first
// form, all the same code (134): the mask's address discarded as a statement; a one-element array; a two- and a
// four-element array; a one-member and a two-member aggregate; a byte-and-long overlay; a pointer to the mask read at both
// tests; an inline test taking the mask by const reference; the same-root test in an inline function taking the mask by
// pointer, taking it by value, or comparing two named roots; the whole predicate in an inline function (declining or
// admitting, as a conditional expression or as two returns). The optimizer promotes every one of them back into BL.
// Named roots under `if (specified)` 245 (one or two locals); `same` by a conditional expression 228.
// Diagnostics, reverted at once: a volatile mask 259 (879 B: frame 0x14 and the mask at +0x13, but the flags byte is then
// shared across the root calls in BL and the entry stays in memory); the root calls through a stand-in that writes a
// global 132 with the mask local (mask still in BL), 136 with the mask used only after the calls, 229 with no mask local;
// one, two and one-at-the-top extra uses of the entry (stores to a scratch global) 254/251/249: with two the entry gets a
// callee-saved register with a home and the first root borrows it, retail's shape, but the register is EDI (the actor
// leaves it for the loop) and the mask keeps BL. So the mask wins BL from every other value however it is spelled, and a
// second byte value shared across the root calls takes BL when the mask cannot; retail's loop has neither in BL.
// M3 lane 16 r150 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all MATCH; control 134, aligned 109, register-masked 49).
// Same code as this body (134): the joint index declared and set to NONE first with the early exit returning it; the
// search loop moved whole into an inline function that returns the found index (forced inline; left to the compiler it
// stays out of line, 467 at 639 bytes); the iterator's three stores in an inline set-up function; a first-entry inline
// function (the three stores and the first step) driving a `for` loop; the mask as the only member of a local aggregate;
// the mask's address taken in a no-op statement (diagnostic). One function-scope mask byte also assigned above the
// slot-flag test and tested in both arms 231 (862 bytes: `and al, 0x20` there, where retail keeps the whole flags
// byte in AL for two `test al, 0x20`). Diagnostic, reverted at once: a volatile mask on this body 254 (879 bytes, frame
// 0x14 and the mask at +0x13, but the flags byte is then shared across the root calls in BL and the entry stays in
// memory). Re-measured: the slot views ahead of the actor 137. Reading of retail's head: the incoming actor index sits in
// EDX because ECX already belongs to the iterator address for the first step (retail forms that address ahead of the
// actor-index store), the unit index chain stays in ECX and the object table goes to ESI because EAX is not free there;
// none of the forms above moves either.
// M3 lane 2 r117 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all matched; control 123, aligned 105,
// register-masked 48): the mask, the entry, both, the `same` flag and the element each read through a const reference
// 123 (five forms, all the same code as this body). Diagnostics (reverted at once): a call to an unresolved function
// at the top of the loop body 245 (867 B), after the mask 249 (869 B), after `same` 245 (874 B); the mask stays in BL
// and the entry in memory in all three. `inline` on 0xbaf40 and 0xbaf80's definitions (diagnostic, full check) leaves
// this function unchanged and loses eight matched callers elsewhere, so 0xbaf40's memory summary, the lever the notes
// above left open, is not the cause; open as before: retail gives EBX to the loop entry (with a home it reloads after
// the roots), spills the mask byte and frames 0x14.
// M3 lane 2 r120 (fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70, all MATCH; control 123; a/m = aligned / register-masked
// aligned unmatched lines, control 82/48): the found block's flags read into a byte local ahead of the slot-flag test 140
// (863 B, a 82/49); the default arm's five stores through the slot state view in the siblings' order (object, near, seat,
// far, flags) 249 (878 B: the slot pointer takes EBX); only the default object store through the slot state view
// (`state->unknown1c = element->object_index;`) 230 (862 B, a 79/45): that gives retail's found block exactly - the flags
// load hoisted above the slot-flag branch with `test al, 0x20` in both arms and the flags re-read after the object store -
// because a store through one view and reads through the other are not disambiguated. Loop, with the 0x20/0x40 reads split
// between the selection view and the slot state view: `same` from the selection's flags, the decline's 0x20 and 0x40
// through the state view, no mask local 235 (868 B, a 62/49): the entry then takes EBX with its home and root 1 borrows EBX
// (retail's loop allocation), but the state reads stay slot reloads and nothing is stored at F+0x13; five other splits
// 234/243/236/245/235 (865-867 B); `same` from `(selection->flags & 0x20) == 0x20` with the mask local assigned after it
// (or before it) and used only by the decline 243 (867 B, a 68/29, first difference +0x4): frame 0x14 and the masked byte
// spilled at F+0x13 as retail, but the full flags byte is then shared into BL for the 0x40 test (retail re-reads memory) and
// the entry stays in memory; that with `(flags & 0x20) &&` and `specified &&` 244 (a 70/32); the decline's 0x20 through the
// state view with the mask local 235; the state view for `same` and the selection's for the decline 227 (862 B, a 79/50);
// the 0x40 test through the state view on the mask-after form 235 (the mask back in BL). With the found-block store on top:
// the mask-after form 245 (868 B, a 65/26), the no-mask split 237 (869 B, a 59/46). Reading: the masked byte, the full flags
// byte and the entry contest BL/EBX; retail spills the mask, re-reads the flags and gives the entry EBX, which none of these
// gives at once. Body unchanged.
// M3 lane 1 r141 (fast with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70 and 0x1ba5c0, all MATCH each run; control 123 at 861 B,
// aligned 105, register-masked 50). The slot data-block form of build/m3-reports/FORMS-slot-data-block.md is round 39's 134
// (listed above); it does not apply here. Reading: retail tests the spilled mask as a plain non-zero byte (`mov cl, [esp +
// 0x13]; test cl, cl`), re-reads the flags from memory for the 0x40 test after the two root calls, and in the tail loads the
// flags byte once ahead of the slot's byte test and tests `al, 0x20` in both arms, reloading it for the 0x29 update after
// the object index store (the index takes EAX). Forms: the mask assigned inside the same-root test with plain non-zero tests
// 134 (the code of the plain-mask form: the mask keeps BL); that with `== 0x20` at the later test 123 (same code as this
// body); the same-root result set under `if ((specified = flags & 0x20) != 0)` 241; the mask computed ahead of the element
// lookup 242 (864 B); the loop as `for (entry = first; entry != NULL; entry = next)` 123 (same code), as `entry = first;
// while (entry != NULL) { ...; entry = next; }` 123 (same code), with the joint index read through the entry after the loop
// 123 (threaded back, same code), the `for` with plain non-zero mask tests 134. Diagnostic, removed (a local copy serving
// one of two reads of the same flag): the flags tested directly in the same-root test and the mask local read only at the
// later test 244 (868 B) but frame 0x14 with the mask at +0x13 and aligned 90: the raw flags byte then takes BL across the
// root calls for `test bl, 0x40`, so the entry still has no register. Tail: the else arm's 0x29 update written last (after
// both radii) 122 (aligned 99: the seat, far radius and flags stores then come in retail's order; a statement order, one
// point, not kept), object, near, seat, far, flags 122 (same code), object, flags, near, seat, far 124, object, near, far,
// seat, flags 124; a bool read from the 0x20 bit ahead of the slot's byte test and used in both arms 236 (866 B), with the
// update last 236; the flags byte in a local there 140, with the update last 139. Body unchanged.
// M3 lane 11 r145 (H2M fast with 0x1b8c80/0x1b8d40/0x1ba990/0x1b9e70/0x1ba5c0, all MATCH each run; control 123): the
// decline as nested ifs (`if (element->unknown86) { if (!bit40 || !same) { decline; continue; } } else if (specified &&
// !same) { decline; continue; }` then the accept) 252 (881 B); the slot's bool read and set as `state->unknown0c[0]` 123
// (same code); the decline's 0x20 test re-read from the flags with the mask local only in `same` 243 (867 B, first
// difference +0x4); the decline's test through a bool named from the mask after `same` 241 (866 B); every selection field
// read and written through the slot state view (`state->unknown1c`, `seat_index`, `flags`, `unknown28`, `unknown2c`, the
// siblings' spelling), the selection kept only for 0x1b9e70's argument, 220 (864 B). Body unchanged.
// M3 lane 1 r148 (H2M fast with 0x1b8c80/0x1ba990/0x1b9e70, all MATCH each run; control 123): diagnostic re-run of the
// no-mask-local form (244, 868 B): the flags load is shared across both root calls (so the root call is treated as
// writing nothing), the 0x20 result is spilled to [esp+0x13] as retail, and only the shared flags byte in BL for the 0x40
// test keeps the entry out of EBX. New forms: joint index declared first with the sibling 0x1b47b0's `for` iterator loop
// 123 (same code); the selection pointer declared after the parent test 234 (862 B); no state local (slot cast at the
// element-index and timer stores) 123 (same code); no mask local with both 0x20 tests through `state->flags` 243 (865 B);
// the decline decided by a positive `accept` bool (`u ? (flags & 0x40) && same : specified != 0x20 || same`) 123 (same
// code). Body unchanged.
// M3 lane 6 r225 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123, aligned 105, masked 48):
// the two-step byte-reference mask (`byte &mask = specified; mask = flags; mask &= 0x20;`) with the bit-0x40 test through the
// slot state view 235 (866 B: the mask is back in BL once the flags byte no longer contests it), with plain non-zero mask
// tests 234 (865 B); no mask local, both 0x20 tests through the selection and bit 0x40 through the state view 235 (same
// code: the shared mask temp takes BL too), with non-zero tests 234; the mask local read from the state view with bit 0x40
// from the selection 245 (867 B). Reading: any byte value live across the two root calls (mask local, shared mask temp or
// the shared flags byte) takes BL; retail has none (mask spilled at F+3, flags re-read for bit 0x40, entry in EBX).
// M3 lane 1 r160 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123): the iterator's three
// stores as the first statements, ahead of the actor and unit lookups 248 (865 B: the early return gets its own epilogue);
// `same` started false and set under `if (specified)` re-measured 240; the element's root named under `if (specified ==
// 0x20)` and compared with the selection's 240; the entry's index named ahead of the element lookup and used once 123
// (same code); the decline and the join attempt taking the actor index from the iterator record 123 (same code); the
// accept arm as a bare `break` with the joint index read through the entry after the loop 123 (same code). Diagnostics
// (reverted): one unused local ahead of the element, between the mask and the same-root test, or ahead of the entry
// declaration 123 each (same code: the contest is not a symbol-count tie). Reading of retail's loop: the first root's
// result takes EBX across the second root call and the entry is reloaded from its home after it, the actor stays in EDI
// and the mask is the only value left without a register; ours gives the root EDI (reloading the actor every pass) and
// the mask BL. Body unchanged.
// M3 lane 3 r305 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Allocator reading:
// in the first colouring pass the allocator ranks the mask byte above the loop entry, 88 against 45 (the mask's copy
// and `and` count three references in the loop's first block, which references eight values, where the entry counts
// one), so the mask takes EBX and the entry is split into pieces with no register; the flags byte load is a shared
// value whose 0x40 use is re-read from memory. In the no-mask-local form the shared flags byte and the shared mask
// rank 56 each against the entry's 45, the flags byte takes EBX and the mask is spilled as retail. Retail needs the
// entry ranked above both (it would win a tie at 56, being created later). Forms: the entry declared in the `while`
// condition 123; one element local shared by the loop and the tail 123; the flags read through a `byte const &` for
// the mask and the 0x40 test 123; the entry as a pointer to const 123 (same code each); re-measured the no-mask form
// with plain truth tests 244 (868 B). Body unchanged.
// M3 lane 13 r154 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123, aligned 105). The
// head's data-first lookup (retail loads the object table's data before the actor's index arithmetic and takes the
// actor index in EDX): the object table's data bound to an `s_object_header_view *const &` ahead of the actor lookup and
// indexed for the unit 130 (863 B, aligned 102: the actor index then arrives in EDX as retail, but the object data
// loads ahead of the actor data, into ECX; match-only form); that reference declared after the actor lookup 222 (863 B);
// that first form with the decline decided by an if/else flag 130. On the body: the state and selection views declared
// ahead of the actor lookup (they come from the parameter) 126; the decline decided by `bool decline;` set in an if/else
// on unknown86 123 (same code); the decline arm ending in `continue` with the accept test as its own `if` 123 (same
// code). Body unchanged.
// P657: Typed slot-data member 148; one selection guard around root rejection/admission 237/260;
// three-way agreement with a default or exhaustive tests 263/252; agreement-first rejection/admission
// 256/252; named selection requirement 248; rejection set by the three tests 240; entry name 123.
// NOT kept: all keep frame 0x10; the three-way result frees the mask but the full flags byte takes BL.
// The opening loop still spills the entry in place of the mask, and the actor index arrives in ECX.
// M3 lane 12 r188 (h2m fast with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123, aligned 82). Tracer
// readings: in the head the object table's data load is ready at cycle 0 but is given EAX, which the actor index work
// holds until cycle 20, so it is emitted after that work; retail gives it ESI and loads it right behind the actor
// table. 24 single forced allocator and scheduler decisions (colour picks, priorities, cuts, flags, heights, ready
// cycles) gave nothing below 123. Forms: the decline test's mask as a plain truth test 134; both mask tests as truth
// tests 134; the entry's element index named once for the lookup and the accept 242; the unit through the existing
// OBJECT_DATUM_GET macro 123 and through object_header_get 123 (same code each). Body unchanged.
// M3 lane 6 r251 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Allocator reading:
// the mask byte ranks 88 (its loop-top block references eight values) against the entry's 45; the mask forced down to
// 40 (a forced compile, not source) gives the 0x14 frame and the mask at +0x13 but 244, the shared flags byte then
// holding BL across the root calls; a forced-ranking search (30 single decisions) found nothing below 123. Forms: both
// post-loop 0x20 tests as `(flags >> 5) & 1` 123 (same code); the decline as two tests (`u86 && !bit40`, then
// `(u86 || specified) && !same`) with two decline calls 256 (881 B: the calls stay apart, so retail has one call
// site); `same` as `specified == 0x20 ? roots equal : false` 223; the decline's bit 6 as `!((flags >> 6) & 1)` 123
// (same code); the decline ternary's arms swapped with the test negated 232 (863 B); re-measured the tail's byte flags
// local 140. Body unchanged.
// P674: Typed slot data alone 148. Typed data/full slot: retaining the matching selection bit
// 247/252, producing it on equal roots 247/252, clearing a conflicting bit on equality 243/247,
// producing the conflict on inequality 252/257. Six forms recover frame 0x14, but spill the
// derived bit at +0x13 while BL still holds the requested bit. The entry and mask homes differ.
// M3 lane 4 r282 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123; body unchanged). Retail
// re-checked: the mask is computed every pass (`and al, 0x20` then spilled to +0x13 inside the loop), so a mask hoisted
// ahead of the loop is not retail's. Forms: `byte const specified` 123; `bool const same` 123; the join attempt given
// `state` in place of `slot` 123; the iterator declared at the function's top (its stores unmoved) 123 (same code each);
// both slot views declared after the parent test 234 (862 B).
// M3 lane 14 r181 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123, aligned 105): the
// mask read ahead of the element lookup 242 (864 B); `same` started false and set under `specified == 0x20` 240; the
// element index named for the lookup 123 (same code); the loop ended by `joint_index == NONE` in its condition in place
// of the break 257 (875 B); the mask with an explicit byte cast 123 (same code). Body unchanged.
// M3 lane 5 r273 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Retail's found block
// loads the selection flags once above the slot-flag test and tests that byte in both arms (`test al, 0x20`), re-reading
// memory for the default arm's `or`. Forms: the found block's flags read into a byte local used only by the two 0x20
// tests 140 (861 B); the 0x20 test named once as a bool there 236 (866 B), as the masked byte 232 (863 B); `same`
// testing the mask as a plain truth value (the decline keeping `== 0x20`) 123; the slot flag at +0xc through the slot
// record's member 123 (same code each). Body unchanged.
// M3 lane 4 r292 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Allocator reading:
// in the first pass the mask ranks 88, 96 of it from the eight-candidate loop-top block, against the entry's 45 (the
// entry loses 37 for being live and unreferenced across ten decline and root-compare blocks), so the mask takes EBX
// and the entry is split later into pieces ranked 28 and 8. Forms: the decline test reading the 0x20 bit from the flags
// again 244 (868 B); the mask and `same` declared ahead of the loop and assigned in it 123; the actor index read once
// through its address for the actor lookup 123; the iterator's actor index stored after its two reference fields 123
// (same code each). Body unchanged.
// M3 lane 4 r297 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Allocator reading
// unchanged: the element 200 (ESI), the selection 125 (EBP), the mask 88 takes EBX ahead of the actor 67 (EDI); the
// entry is split, its loop-top piece 28. Forms: the iterator brace-initialised 123 (its two reference stores swap); the
// selection formed from the slot's byte address instead of the state view 123; a second entry local for the loop-top
// read and the accept read 123; the entry read through a `const &` at the loop top 123; the iterator and the loop in a
// block of their own (the found block then outside the iterator's scope) 123 (same code each but the first). Body
// unchanged.
// M3 lane 4 r300 (H2M_FAST with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Two forced compiles
// (not source): the entry ranked 100, alone or with the mask ranked 40, 135 each: the loop then has retail's allocation
// (the entry in EBX, the mask stored to +0x13 at its definition and re-read for the later test), but the first root's
// result splits the actor in EDI where retail splits the entry, and the head is unchanged; so the loop needs the entry
// some 44 above its 45 (or the mask that far below its 88). A forced-ranking search (40 single decisions) gave nothing
// below 123. Forms: the same-root test as a file-local inline predicate on the selection and the element, the decline
// testing the 0x20 bit again (no mask local) 243 (867 B: the mask is spilled to +0x13 as retail, the shared flags byte
// takes BL for the 0x40 test; `__forceinline` the same code); that with the mask truth-tested in both places 244 (868
// B); that with the 0x40 bit read through the slot state view 235 (866 B: the shared 0x20 mask then takes BL); the
// object headers' data read into a pointer local ahead of the actor lookup 123 (same code); the actor looked up again
// in the found block 264 (881 B). Body unchanged.
// M3 lane 2 r190 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123), on the head:
// the unit read written as the object-table expression in place 123; through the existing object_header_get 123 (both
// the same code: retail's early object-data load follows its ESI home, taken as soon as ESI is saved, where ours
// waits for EAX); the mask local typed `char` 123 (same code); the slot state and selection pointers declared ahead of
// the actor 126; the early return ahead of those two declarations 234 (862 B). Body unchanged.
// M3 lane 3 r352 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). Forms: the mask
// as `bool specified = (selection->flags & 0x20) != 0` with truth tests 241 (863 B), as `? true : false` 241; the mask
// typed `long` 249 (872 B: the frame is then retail's 0x14 and the mask has a stack home, but as a dword at +0x18, and
// the loaded flags byte takes BL and serves the 0x40 test too); the loop as `for (entry = function_26f0c0(&iterator);
// entry; entry = function_26f0c0(&iterator))` like this file's sibling slot functions 123, with the entry declared in
// the for statement 123, with `entry != NULL` 123, as a first lookup ahead of a `while (entry)` with the next lookup
// at the body's end 123 (all four the same code as the kept loop). Body unchanged.
// M3 lane 5 r290 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). The ledger
// block by block: the mask's 88 is 96 from the loop-top block (three references at 2, doubled for the loop, times
// the eight candidates that block references) plus 8 for the else arm's test, less 16 for four blocks spanned unread;
// the entry's 45 is 28 from its first lookup's block, 32 from the loop top (one reference), 16 from the next lookup
// and 6 from the accept, less 37. With n the loop-top block's count the mask is 12n - 8 and the entry 4n + 13, so the
// entry only wins at n <= 2: the element lookup (entry, index, table, data, element) would have to sit in another
// block than the mask's definition and first test. Retail's rows there are in that order (the whole lookup, then the
// flags byte); ours loads the flags byte inside the lookup. Forms: the mask and `same` assigned in a `do { } while
// (0)` 123; the lookup through a file-local inline taking the entry 123; the lookup in a braced block of its own
// ahead of the mask 123; the root compare through a file-local inline taking the two object indices 123,
// `__forceinline` 123 (the same code each); the lookup under an `entry ?` test 245 (868 B: the test is emitted).
// Re-measured: the entry's element index named ahead of the lookup 123. Body unchanged.
// M3 lane GA r71 (fast with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70 and 0x1ba5c0, all MATCH each run; control 123,
// 18 valid trials; body unchanged): the slot data-block form (`s_slot_4c_data *data = (s_slot_4c_data *)slot->unknownc;
// s_seat_selection *selection = &data->selection;`) tested on this 123 body scores 123 (same code when keeping
// `((s_slot_4c *)slot)->unknown24 = 0`, 148 when zeroing `selection->unknown8` because retail reloads `slot` at
// 0x1ba3bc; default stores in retail order on it 147; with no mask local 238 at 863 B, first +0x4, `bl` still holding
// raw `flags`), confirming that form does not apply here. Also on this 123 body: joint-typed slot view (`bool waiting`
// member) 123, plain two-step `specified = selection->flags; specified &= 0x20;` 123, loop-local `byte flags` 123,
// tail bit-6 as `(flags & 0x40) != 0` 123, `short invitation` local 123, bitfield union for bit 6 123, negated
// positive ternary 123, slot views declared between `actor` and `unit` 123 (`state` after parent test 123), all same
// code; single-exit `if (unit->parent_index == NONE)` with `joint_index` at top 135; `same` set in `if (specified ==
// 0x20 && ...)` 141 (869 B, +0x4); no mask local with bit-6 shift `((flags >> 6) & 1)` 243 (867 B, +0x4: folds back
// to `test bl, 0x40`); `bool decline` via `if (unknown86) ... else if (specified == 0x20)` 238 (868 B, masked 58).
// M3 lane 15 r194 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 123). A forced-ranking
// search (57 single decisions) gave nothing below 123. Forms: the loop rotated by hand (the first lookup ahead of an
// `if`, then a `do { } while` with the next lookup in its condition) 240 (862 B); the loop's element bound to a
// reference 123; `same` inverted into a `different` bool (`specified != 0x20 ||` the roots differ) read by both decline
// tests 125 (861 B); the selection bound to a reference for the whole body 123; the loop as `for (;;)` with the lookup
// and a NULL `break` at its top 123. Body unchanged.
// M3 lane GB r73 (200+ fast trials across 17 batches + 53-try permuter with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70 and
// 0x1ba5c0, all MATCH each run; control 123 at 861/861 B, al=105, mk=77, ms=51). KEPT 123 -> 3 (-120, plain confirmed,
// 861/861 B, 246/246 insns, al=2, mk=0, ms=0, first diff +0x1cb): outer single-exit `long result = NONE;` around
// `if (unit->parent_index == NONE)` with inner `long joint_index = NONE;`, no `specified` mask local (single `bool
// accept` computed from `(selection->flags & 0x20)` and the two `0xbaf40` calls, refined in `if (element->unknown86)` /
// `else if (!(selection->flags & 0x20))` with `if (accept)` join and `else joint_decline(...)`), default stores in retail
// order with `state->unknown1c = element->object_index;`, and `failed:` setting `result = NONE;` into `done: return
// result;`. Matches 243/246 insns verbatim (first 131 consecutive insns exact: 0x14 frame, EDX actor_index, hoisted ESI
// object-table data, shrink-wrapped push ebx after jne 0x1ba3c9, EBX loop entry with [esp+0x14] spill home and [esp+0x13]
// mask spill, first 0xbaf40 result borrowing EBX leaving EDI actor untouched, memory 0x40 test, hoisted al flags and
// re-read after [ebp] store, exact epilogue `pop ebx; pop edi; pop esi; or eax, -1`). Left: only `mov edx, [esi+0x80];
// mov [ebp], edx` vs `eax` at +0x1cb/+0x1d6 and `je` to the failed epilogue vs `je 0x1ba3c6` at +0x345. Other trials: adding an inner
// label before `result = joint_index` for `else goto` in `failed:` fixes the `je` target to score 2 (not kept: extra
// label); `result` declared before `actor` 14 (0x4f55f0 takes ECX); `selection->object_index` in the default arm 138 (no
// flags hoist/re-read); `result` returned via `return NONE` in `failed:` 32/33 (`push ebx` moves to top); pure no-goto
// `bool failed` 16 (drops `cmp ebx, -1; je`, exact epilogue); `state->selection.seat_index` in the waiting arm 129 (865
// B, shifts `O[131]`/`O[133]` to `eax`, proving `O[131]` needs +1 scratch-cursor step after `O[126]` `cx`); slot data
// block (`slot->unknownc`) 2/235; `c_flags`/bitfield/raw-mask wrappers 122/128/141/152; `0x1add50` uninit `joint_index`
// + `goto found` 2/235; early `return NONE` + `accept` without outer `result` 235 (`t_flags` still beats `entry` for BL);
// single-exit `joint_index` without outer `result` 238 (`entry` takes EBX, `push ebx` at top); permuter on score-2 base
// (53 tries, 733 s, --fast --jobs 1 --anneal) best 2.
// M3 lane 8 r281 (fast screens with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70 and 0x1ba5c0, all MATCH each run; control 3).
// LEAD (match-only, 2): the failed path as `result = joint_index; if (joint_index != NONE) { release; result = NONE; }`
// gives retail's `cmp ebx, -1; je` to the shared `mov eax, ebx` exit; `joint_index = NONE` after the release with one
// `result = joint_index` (and the same with the success path falling into it through a label in place of `done`) 15
// (863 B: `or ebx, -1; mov eax, ebx`); `result = joint_index` ahead of the joint block with the failed path setting
// NONE 18; `result` uninitialised with `else result = NONE` 235. Left on the lead: the default arm's object index
// load takes EDX where retail takes EAX (the scratch cursor stands at EDX after the seat block's four temporaries and
// the hoisted flags byte holds EAX; retail's picks fit the default arm being allocated before the seat block). On the
// lead, each 2: the object index read into a local in the arm, the bit-6 store without `!= 0`, as `(flags & 0x40) !=
// 0`, the slot's byte in a named bool; the store through `selection->object_index` 141; the seat read through `unit`
// 256 (842 B). A forced-ranking search over the 64 register picks found no single pick that matches. Body unchanged.
// M3 lane 1 r215 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Allocator reading
// on the 2 lead: the default arm's object-index load is a scratch temporary, not one of the colouring picks; its search
// starts at EAX but finds EAX and ECX bound over its lifetime and takes EDX. A forced-ranking search of 40 cut, flag and
// priority decisions on the lead gave nothing below 2. Forms: the slot-byte test negated with its arms swapped (the
// default arm first) 34 (that arm is then laid out first and its load takes ECX); on the lead, the flags `|= 0x29`
// written first in the default arm 139, the object index stored last 141, read through a fresh element lookup 120
// (867 B), every default store through the slot-state view (as 0x1b9640 writes them) 178 (875 B), the arm's test
// nested as `else { if (...) }` 2 and the slot byte in a named bool 2 (same code each). Body unchanged.
// M3 lane GD r16 (26 compiled fast trials with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70, 0x1ba5c0 and 0x1b9640/0x1b9890/
// 0x1b99d0 MATCH; control 3 at 861/861 B, 246/246 insns, al 2, mk 0; FORMS-slot-data-block already confirmed not to
// apply here; body unchanged): on main (3): dropping redundant `result = NONE;` in `failed:` 8 (`or eax, -1` moves
// before `pop ebx`); `if (joint_index != NONE) { release; result = NONE; } else result = joint_index;` 3 (same code,
// `else` folds to NONE); outer `bool failed = false;` ahead of `if (joint_index != NONE)` 16 (249 insns). On the
// score-2 lead: `&&` in both waiting/default arms 146 (247 insns, `al 9`), sequential `if`s 150 (`248`, `al 7`, shifts
// default load to `eax` via extra `edx` reload), outer `flags & 0x20` 142, negated `&&` arms first 146, empty-if-else
// arms 2; `selection->object_index` + `state->flags |= 0x29` 146, `state->unknown1c` + `state->flags |= 0x29` 145,
// `state->seat_index = NONE` 141, `state->unknown28/2c` 146, three separate bit sets (`0x01/0x08/0x20`) 2, `near_radius`
// before `state->unknown1c` 6, reversed `selection->object_index == actor->unknown26c` 4, `state->seat_index` in waiting
// arm 129 (`al 2`, shifts `O[131]` to `eax`), `object_header_get` 2, `((s_slot_4c *)slot)->unknown1c` 2, reusing `unit`
// reload / new `actor_unit` local 2 each, named `bool waiting` field on `s_slot_4c` 2, seat ternary 138, shared vehicle
// init inline helper taking `state` 178 / `selection` 141 / both 2, `selection` from `(byte *)slot + 0x1c` 2.
// M3 lane 1 r218 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Allocator reading
// on the 2 lead: the default arm's object-index load is a plain step of the scratch rotation (EAX, ECX, EDX). It comes
// right after the waiting arm's seven temporaries (the bit-6 byte, the 0x26c compare, then the seat block's index,
// table, data, record and seat short) and lands on EDX. The waiting arm's registers are retail's, so retail has one
// more step between the seat block and that load. Diagnostics (not kept): with a plain copy in place of the 0x1b8c80
// call (one more temporary in the waiting arm) the load takes EAX; dropping the default arm's `|=`, its float stores,
// its seat store or the post-arm 0x20 test each leaves EDX. Forms: the 0x1b8c80 argument, the 0x26c compare or both
// read through `state->unknown1c` 3 on main, 2 on the lead (same code); the flags byte read into a local ahead of the
// slot test and tested in both arms 20 (19 on the lead: the load then takes EAX as retail, but the slot load and the
// whole waiting arm move one register on); that local declared only around the default arm's test 3/2 (same code);
// the seat read through the head's unit 256 (842 B), through a named vehicle unit pointer 2 (same code). Body unchanged.
// M3 lane 8 r286 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3; the 2 lead rebuilt
// at 2). Allocator reading (scratch temporaries, lead): the 0x1b8c80 call's argument and result are pre-bound, the
// waiting arm's own temporaries are the bit-6 byte (ECX), the 0x26c compare (EDX) and the seat block's five (EAX, ECX,
// EDX, EAX, ECX), leaving the cursor at EDX for the default arm's object-index load with nothing busy; with the seat
// block deleted (diagnostic) the load still takes EDX (six fewer temporaries), so retail needs exactly one more cursor
// step between the seat short and that load. Forms on the lead: the seat through a file-local inline getter 227 (836
// B); the seat read with a `(short)` cast, through a `long` local, through a pointer or a reference to the seat field,
// the object index through a pointer to either field 2 each (same code); the seat store moved after the if/else
// behind a flag set by the 0x26c test 65 (864 B), the flag assigned from the compare 146 (871 B), behind a `goto` to a
// label after the default arm 2 (same code: the scratch order follows the final layout); the bit-6 value spelled
// `& 0x40` or without `!= 0` in the 0x1ba990 argument, the waiting arm or both, or as a ternary 2 (same code); the
// default test as `!= 0x20` or `!((flags >> 5) & 1)` 2 (same code), as `~flags & 0x20` 151 (868 B); the near radius,
// seat or far radius stored through the slot-state view 142, 141, 144 (the flags byte is then not hoisted), both
// radii 146 (871 B); re-measured the object index stored through `selection->object_index` 141. Body unchanged.
// M3 lane GD r22 (34 compiled fast trials across 3 batches with 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70, 0x1ba5c0,
// 0x1b9640, 0x1b9890 and 0x1b99d0 all MATCH; control 3 at 861/861 B, +0x1cb, 246/246 insns, mk 0; body unchanged).
// Slot-data-block form re-confirmed inapplicable (`slot` reloaded at 0x1ba3bc for `unknown24 = 0`); `s_seat_selection::
// flags` confirmed 1 byte (`unknown7` read later in the file). On main (3): direct `return joint_index`/`return NONE`
// in `failed:` 235 (248 insns); `if (joint_index == NONE) { result = joint_index; goto done; }` 3 (same code). On the
// match-only score-2 lead (`result = joint_index` in `failed:`): union bit6 `TEST_FIELD_BIT`, `(flags & 0x40) >> 6`,
// pointer-add / byte-mul-12 / `0xffffu` / `*(short *)((byte *)object_get + 0x1fc)` / header-ptr / `s_slot_object_view &`
// seat lookups, `flags = flags | 0x29` / `(byte)` cast, `*(long *)((byte *)slot + 0x1c)`, explicit `goto after_init`,
// manual `element_502424_get`, `root` / `short seat` / `vehicle` / `sel_obj` locals, `s_seat_selection &` /
// `s_4c_element &` / `long const &obj`, shared outer `element`, `goto set_seat` after default, default-first with
// `goto is_waiting`, `((byte *)state + 0x1c)`, `*(word *)&selection->flags & 0x20`, `*((byte *)slot + 0xc) != 0`, and
// nested post-join / `1b9e70` `if`s all compile to the exact same `score 2` code (`edx` at +0x1cb). Also tried:
// `(word)actor->unknown018` 134 (250 insns); `if (joint_index == NONE) goto failed;` 3 (+0x145); swapping the two
// `element_index != NONE` stores 4 (+0x137); `!waiting` `goto do_default` 33 (lays default arm first at `ecx`, showing
// `or al, 0x29` preserves the continuous mod-3 scratch cursor across its forced `al` pick and `call 0x1b8c80` does not
// reset it, with waiting arm shifting to `dl`/`eax`/`ecx`/`edx`/`eax`/`ecx`/`dx`). Body unchanged.
// M3 lane 7 r281 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3; the 2 lead rebuilt
// at 2). Allocator reading on the lead: the default arm's object-index load is the twentieth scratch temporary of the
// EAX/ECX/EDX rotation, and the seat block's five (the index product, the object table, its data, the record and the
// seat short) come right before it (diagnostics: the seat replaced by a constant, the load takes ECX; the bit-6 value
// replaced by a constant, ECX; the load removed, its temporary goes). Every rotating temporary from the joint head to
// the seat short already has retail's register, so retail has exactly one more rotating temporary (or a preferred EAX
// pick) between the seat short and that load, with no instruction of its own. Forms on the lead: the default arm's
// 0x20 test through the slot-state view's flags 142 (861 B, the flags byte is no longer hoisted); the default stores
// in a file-local inline taking the selection and the object index 141, as `__forceinline` 141; the waiting arm's 0x20
// test through the slot-state view 142; its bit-6 value read through the slot-state view 143 (865 B). Body unchanged.
// M3 lane GD r27 (18 compiled untried fast trials on the score-2 lead with 8 peers 0x1b8c80, 0x1b8d40, 0x1ba990,
// 0x1b9e70, 0x1ba5c0, 0x1b9640, 0x1b9890 and 0x1b99d0 all MATCH each run; control 3, lead 2 at 861/861 B, +0x1cb;
// slot-data-block form inapplicable; body unchanged): on the lead, `memcpy(..., 2)` for seat, `memcpy(..., 4)` into
// `state->unknown1c`, 4-byte struct copy into `state->unknown1c`, 2-byte struct copy for seat, `(dword)` cast on
// `state->unknown1c`, `*(word *)` seat store/read, `__forceinline` seat getter, and `__forceinline` default-arm helper
// taking `(state, selection, element)` all compile to the exact same `score 2` (`edx` at +0x1cb); `memcpy(..., 4)`,
// 4-byte struct copy, or `*(long *)selection` through `selection` 141 (861 B, flags reload dropped); seat store through
// `((s_seat_selection *)&state->unknown1c)->seat_index` or `((s_seat_selection *)((byte *)slot + 0x1c))->seat_index`
// 129 (865 B, reloads `slot` into `edx` and flips +0x1cb to retail's `eax`); default arm in 0x1b9890 order 123 (861 B),
// `seat_index = NONE` first 8 (861 B, still `edx`), `flags |= 0x29` right after `unknown1c` 8 (861 B, still `edx`);
// `!TEST_FIELD_BIT((selection->flags >> 5) & 1)` in default arm 216 (861 B, frame 0x10). Body unchanged.
// M3 lane 16 r247 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch reading:
// with the slot's byte in a named bool and the flags byte in a byte local ahead of the slot test, the default arm's
// object-index load takes EAX as retail, but the scratch search for the slot pointer then finds EAX busy and moves the
// rotation on, so the whole waiting arm comes out one register on (20); the flags local alone 20 (re-measured). So the
// extra rotation step retail has lies after the seat block, not ahead of the waiting arm. Forms: the default arm's
// object index through a file-local inline getter 3; the default arm's 0x20 test through a file-local inline bool
// predicate 3, that predicate at the waiting and default tests 3, at those and the post-join test 3 (the same code
// each). Body unchanged.
// M3 lane GD r31 (27 compiled untried fast trials across 2 batches with 8 peers 0x1b8c80, 0x1b8d40, 0x1ba990, 0x1b9e70,
// 0x1ba5c0, 0x1b9640, 0x1b9890 and 0x1b99d0 all MATCH each run; control 3, match-only lead2 2 at 861/861 B, +0x1cb,
// al=2, mk=0; slot-data-block form re-verified inapplicable at 2; body unchanged): on main, 0x1b8070 sibling `failed:`
// with `return NONE` after release inside `if` 33 (+0xc, moves `push ebx` to top), with outer `joint_index` 33, with
// early `return NONE` and no `result` local 235 (248 insns). On lead2: `s_502424_element` target field, nested unit
// sub-struct for seat, `*(dword *)` on `state->unknown1c`/`element->object_index`, `else { if (flags & 0x20) goto
// after_init; ... }`, `(flags & 0x20) == 0`, `flags |= 0x20/0x08/0x01`, inline `set_default_radii`, `((long *)slot)[7]`,
// `seat & 0xffff` diagnostic, dropping top `unit` local, `register` on `state`/`selection`, local `unit_index` in
// waiting arm, `(word)` seat cast, `actor->unknown018 & 0xffff`, `union` `s_slot_4c`/`s_seat_selection`, inverted
// `actor->unknown26c != selection->object_index` (`if {} else` or `goto after_init`), split post-join `if`s, `(bool)`
// bit-6 cast, and inline `unit_get_local` all emit identical `score 2` (`edx` at +0x1cb); `bool has_target` ahead of
// slot test 156 (866 B); `*(long *)((byte *)selection)` and `*(long *)(void *)selection` 141 (same-base pointer still
// skips flags reload). Body unchanged.
// M3 lane 12 r241 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Allocator
// reading on main: when the scratch registers are handed out, both arms' 0x20 tests and the `|= 0x29` are still
// memory-operand instructions on the selection pointer (the byte register comes from the last pass, which walks each
// block backward and takes the first dead register, EAX; the common load is hoisted above the branch after that), so
// the flags hoist is not a shared value of the arms and no flags spelling can add a rotation step. The default arm's
// object-index load is the rotation step right after the seat short (ECX), with nothing busy, hence EDX. Retail's
// sequence is also what comes out if the join's far-radius load (EDX, because EAX and ECX are busy there) were handed
// out before the default arm's load: the load then starts at EAX and every later pick is unchanged. Forms: both arms'
// 0x20 tests through the slot-state view with the default arm's object index stored through the selection 174 (873
// B, first difference +0x51: the slot pointer then lives in a register through the loop); those tests with the body
// as it is 176 (873 B); those tests with the object store and the `|= 0x29` through the slot-state view 135 (869 B);
// those tests with every default store through the slot-state view 128 (872 B); all three 0x20 tests (both arms and
// the join) through the slot-state view 174 (876 B). Body unchanged.
// M3 lane 3 r366 (whole-file screens in the reduced image with 0x1b8c80, 0x1ba990, 0x1b9e70, 0x1b8d40 and 0x1ba5c0;
// control 3, the 2 lead rebuilt at 2; every number below is on the lead). New allocator reading: the default arm's
// object-index load takes EAX, with every later pick unchanged, as soon as the allocator treats the value as a
// colouring candidate of that block instead of a scratch temporary (the candidate takes the first free register, and
// the rotation still stands at EDX for the join's far radius). It is a candidate only when the read cannot be folded
// into the store: (1) a second real use: the value stored through both views (`selection->object_index =
// state->unknown1c = element->object_index;`, either order, or as two statements) gives retail's EAX load and
// retail's order with one extra `mov [ebp], eax` (122, 864 B; three references in the arm's block); (2) a store
// between the read and the object store: a local read first, then the near radius, then the object store 4 (EAX,
// but the near store precedes the object store); the seat store between 6 (EAX, only the seat store early); near
// and seat between 6; near, seat and far between 121; the flags `|=` between 139. Retail stores object, near, seat,
// far, flags in that order with nothing ahead of the object store, so what is missing is a second reference to the
// loaded value that reaches the allocator and leaves no instruction. Second uses that are removed before the
// allocator (each 2, the load back on EDX): an empty `if` on the local, an empty inline taking it, a `(void)` use,
// the same store written twice through one view (written twice without a local 131). A store back to the element
// after the object store 125, last in the arm 122, from the selection 130 (each emits the store). Also 2 each, the
// same code as the lead: the read ahead of the arm's own test (the load is sunk to the store); an out-parameter or
// reference getter; a const or plain reference bound to the local or to the field; `register`, `const`, `dword` and
// 64-bit locals; the radii as constant locals; a duplicate seat or near store ahead of the object store (removed as
// dead); the five stores in a file-local inline taking the object index and the radii by value, the radii by const
// reference (object index before or after them) or as a pair behind a pointer (the pair by value 191); the join's
// object index read through `state->unknown1c` at both uses (at one use 31). Worse: the read ahead of the slot test
// 146 (the load stays there); a function-scope local assigned in the arm and again ahead of the join 4 (5 on main:
// the join's load moves above its flags test, the arm's load stays on EDX), that local live into the join 178 (on
// main). Body unchanged.
// M3 lane 1 r225 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch reading on
// main: the default arm's object-index load is the temporary right after the waiting arm's seat block (index EAX,
// table ECX, data EDX, record EAX, seat short ECX), with nothing busy, so it takes EDX; no other allocation order of
// the existing temporaries gives retail's registers, so retail has one more rotating step between the seat short and
// that load, or a preferred EAX pick for it. Forms: a redundant `result = NONE;` at the top of the default arm 3; the
// join's element pointer read through a const reference to it in the default arm 3, through a second pointer local 3,
// declared as a const pointer 3 (the same code each); the waiting arm's seat value in a local read through a const
// reference 5 (the seat short then reuses the dying record register, AX, which leaves the rotation where it was, so
// the default load takes ECX: one step back where retail needs one forward). Body unchanged.
// M3 lane 6 r303 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch reading
// unchanged: the seat block's five rotating temporaries (EAX, ECX, EDX, EAX, ECX) are followed directly by the default
// arm's object-index load (EDX). Forms: the selection's object index read once into a local for the 0x1b8c80 argument
// and the 0x26c compare 177 (873 B: the compare no longer re-reads memory); bit 6 stored as `(flags & 0x40) == 0x40`
// 212 (866 B, the head changes); the 0x1b8c80 result in a named local ahead of the element store 3 (same code); the seat
// read through a named const pointer to the rider's object in its own block 3 (same code); the fallback's 0x26e940
// result assigned straight to the joint index without the element-index local 162. Body unchanged.
// M3 lane 7 r287 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Forms: the waiting
// arm's seat read through the object header getter's object pointer 3 (same code); the default arm's object index
// read from the element looked up again by the joint index 120 (867 B, first +0x51); the 0x26c compare with its
// operands swapped 5 (+0x196); the 0x1b8c80 argument read through the slot-state view 3 (same code); the rider's
// object index in a function-scope local used at the top lookup and at the seat read 253 (first +0x2). Body unchanged.
// M3 lane 11 r222 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the default arm
// as `else { byte flags = selection->flags; if (!(flags & 0x20)) ... }` 3 (same code); with the `|= 0x29` written as
// `selection->flags = flags | 0x29` 141 (first +0x51); the waiting arm's seat read through the head's `unit` local
// fetched again 3 (same code); its 0x26c compare against `state->unknown1c` 3 (same code); the 0x1b8c80 argument
// through `state->unknown1c` with the default arm's store through `selection->object_index` 141 (+0x51). Two
// forced-ranking search runs show the default arm's object-index load (EDX here, EAX in retail) as a scratch
// temporary picked before the post-pass, so neither view moves it. Body unchanged.
// M3 lane 12 r245 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Forms after the
// sibling slot tests 0x1b9640 and 0x1b9890, which store the radii and flags through the slot-state view: all five
// default stores through the slot-state view 175 (873 B, +0x51); the default arm's object store through the selection
// alone 141 (+0x51); the waiting arm's 0x1b8c80 argument and 0x26c compare both through the slot-state view 3; the
// slot's byte flag read as the slot-state view's first byte 3, as the slot's data-block byte 3 (the 3s the same code);
// re-measured: the waiting arm's seat store through the slot-state view 129 (865 B). Body unchanged.
// M3 lane 2 r212 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Second references
// to the default arm's loaded object index that might outlive the fold and leave no instruction, each the same code
// as main (3, the load on EDX): the store's value as `flag ? index : index` on the slot byte; the store written in
// both arms of an `if` on the slot byte; the value as `(flags & 0x20) ? selection's index : element's index` (the
// arm's own test already decides it); `index | index`; `index & NONE`; the element's index stored back to itself
// ahead of the object store; the waiting arm's seat stored back to itself after its store. All seven are gone before
// the scratch registers are handed out. Body unchanged.
// M3 lane 11 r224 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the 2 lead rebuilt
// at 2). On the lead: the waiting arm's 0x26c compare through the actor fetched again 177 (874 B); the default arm's
// flags as `|= 0x01 | 0x08 | 0x20` 2; the element pointer declared `const` with the slot byte in a `bool const` ahead of
// the arms 2; the slot byte read into a bool ahead of the element lookup 2; the seat read through the head's unit
// local assigned again in the seat block 2 (the four 2s the same code). Body unchanged.
// M3 lane 3 r372 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch reading on
// main, unchanged: the default arm's object-index load is the twentieth scratch temporary, taken at cursor EDX with nothing
// busy, right after the waiting arm's seat short (ECX); the waiting arm's registers are retail's, so retail has one more
// rotating step there with no instruction of its own. A fast annealing permuter run on main (613 s, 49 tries) found
// nothing below 3. Forms: the default test written `(selection->flags & 0x20) == 0` 3; the head's unit pointer `*const`
// 3; the waiting test written `(selection->flags & 0x20) != 0` 3; the waiting arm's seat in a named `short` stored on
// the next line 3 (all the same code). Body unchanged.
// M3 lane 13 r223 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Forms: the
// fallback element creation in a file-local inline taking the actor and the slot 3; the iterator set-up in a
// file-local inline taking the actor, the type and the iterator 3; the selection flags through a byte bit-field
// overlay with the default arm's `|= 0x29` as three bit sets after the far radius 3, those sets placed where retail's
// load, `or` and store sit (after the object store, the near radius and the far radius) 3, in the order 5, 3, 0 there
// 3, and with the arm's tests and the bit-6 copy through the bit-fields as well 3 (the same code each); bit 5 set
// ahead of the object store with the object stored through the selection 145 (865 B, first difference +0x51). The
// missing rotating step still has to come from something between the waiting arm's seat block and the default arm that
// leaves no instruction. Body unchanged.
// M3 lane 16 r262 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Forms: both arm
// tests folded into the slot test (`waiting && 0x20` / `!waiting && !0x20`) 146 (862 B, +0x51); the waiting arm's seat
// read through the actor fetched again by index 176 (874 B, +0xc); `result` declared first, ahead of the actor 10
// (+0x7); the joint index declared at function scope beside `result` 3 (same code); the default arm first under a
// negated slot test with the waiting arm as its else-if 34 (+0x16e). Body unchanged.
// andrewnakas (#2030, 2026-12-12; full build with stand-in headers on r1434, only this function changed): in the
// failed block, the result set to the joint index first and cleared to NONE only inside the `if` that releases the slot
// 2 (the same behaviour; retail's `je` there then reaches the shared `mov eax, ebx` / `ret 8` epilogue at +0x345, as
// retail does). Left at 2: at +0x1ca the default arm's `element->object_index` copy goes through EDX where retail uses
// EAX, a scratch temporary that takes the rotating cursor's next register after the seat block's four temporaries.
// About 25 forms leave it at 2 or worse (the store through the selection view 141), and every spelling that adds one
// cursor step there also moves the waiting arm (19 to 33). The form moves a store, so it is kept only inside a byte
// match. Body unchanged.
// M3 F545 (fast, control 3 at 861 B). Left at +0x1cb and +0x1d6, EDX for EAX copying the default
// object, then the failure jump at +0x345. On the release-result form (2), a typed slot payload with creation
// byte and separate final short 2. Seat pointer across updates and dispatch from the selection 7, from the
// slot 188, object pointer from admission through dispatch 2, flags pointer after joint lookup 122, seat and
// object pointers together 7. Flags read or updated between target read and copy 141/140. Flags captured after
// the copy and updated at the near radius, built bit by bit, or read between radii 2 each. One target index
// for both transfers 2, through validation 130 (EAX copy but DX seat and CL flags), through the range call 60,
// selecting the source by address 191. NOT kept: order, only one point.
// M3 lane 6 r316 (fast screens with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the release-result
// lead rebuilt at 2). Forms: the waiting arm's seat read through a file-local typed getter taking the type mask 3
// (same code); on the lead, the waiting arm's seat store through a file-local inline setter 2, the 0x1b8c80 result
// stored through a file-local inline element setter 2, the join's element pointer declared in the outer block beside
// the joint index 2 (the three 2s the same code), the default arm's object store through a file-local inline setter on
// the selection 141 (+0x51). The default arm's EDX load is not chosen by the pass after allocation. Body unchanged.
// M3 lane 1 r241 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). The two arms
// nested under the selection's 0x20 test instead of the slot byte (`if (0x20) { if (slot byte) waiting } else if (!slot
// byte) default`) 142 (868 B, first +0x51: the flags byte is no longer hoisted); the same with the default arm first
// under the negated 0x20 test 157 (866 B); each of those on the release-result lead 142 and 157; the first with the
// default arm's object store through the selection 131 (865 B). Body unchanged.
// M3 lane 8 r311 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the default
// arm's flag update written `selection->flags = selection->flags | 0x29` 3; the same update as `|= 0x20 | 0x08 | 0x01` on
// main 3 (both the same code); the failed path as `result = NONE; if (joint_index != NONE) release; else result =
// joint_index;` 36 (876 B); the fallback's element index copied to the joint index ahead of the slot stores 162 (first
// +0x51, as the direct assignment); the waiting arm's bit-6 value read through a byte copy of the flags 3 (same code).
// Re-measured: the fallback assigned straight to the joint index 162 and the selection's object index in a local for
// the 0x1b8c80 argument and the 0x26c compare 177 (873 B). Body unchanged.
// M3 lane 8 r312 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the
// release-result lead rebuilt at 2). On the lead: a two-caller inline getter for the element's object index (the
// default arm's copy and the failure test) 2; the default arm's radii through a new inline selection setter (near,
// far) 2; the default arm's seat store ahead of the near radius 2; the waiting arm's rider object named and read
// through a `*const &` in its own block 2; the rider index passed through a `long const &` 2; the default arm's object
// index named and stored through a `long const &` 2 (all the lead's code). Body unchanged.
// M3 lane 15 r225 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the
// release-result lead rebuilt at 2). Scratch reading on main unchanged: the seat block's temporaries end at ECX and the
// default arm's object-index load is the next one, at EDX. Forms: the iterator's three stores in reverse order 5 (+0x5a);
// the three 0x1fb7e0 calls as one call with the type picked by a nested conditional in a named local 30 (+0x51); on the
// lead, the default arm's near radius stored ahead of the object index 6 (+0x1ca), the far radius stored second and the
// near radius fourth 4, the slot byte tested as `!= 0` on a byte read 2 (same code). Body unchanged.
// M3 lane 5 r324 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch
// reading on main unchanged (the default arm's object-index load takes the cursor's EDX right after the seat block's four,
// with EAX busy over it). Forms on main: the default arm with the seat store first 9 (+0x1ca), with the flag update first
// 139 (+0x51), with the far radius before the near radius 5; the waiting arm's compare written selection object first 5
// (+0x196); the waiting arm's seat read through the top's unit pointer 256 (842 B). Body unchanged.
// M3 lane 8 r318 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Scratch reading on
// main unchanged: the default arm's object-index load finds EAX and ECX busy and takes EDX. Forms reading the selection's
// fields through the slot-state record in one place each (0x1ba5c0's spelling): the 0x1ba990 call's two radii 176 (873
// B, first +0x51); its bit-6 argument 116 (868 B); the post-join object-index test 32 (861 B, +0x51); the waiting arm's
// 0x26c compare 3 (same code); the 0x1b8c80 argument 3 (same code). Body unchanged.
// M3 lane 2 r231 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the
// release-result lead rebuilt at 2). Reading on main: the slot byte, the table's data pointer, both 0x20 tests and the
// default arm's `|= 0x29` get their registers in the later pass that loads memory operands, after the rotating
// registers are handed out, so none of them moves the rotation; the default arm's object-index load is that arm's only
// rotating temporary and comes straight after the seat short. Forms, each the same code as its base (3 on main, 2 on
// the lead): a vehicle local shared by the default arm's copy and the join's object-index test and 0x1ba990 argument,
// declared in the joint block 3 (2 on the lead) or at function scope 3, the copy as one chained assignment 3; that
// local at the join only 3; the default arm's copy through `result` 3 (2 on the lead); the copy through a file-local
// inline setter taking the slot 3, the same as `__forceinline` 3, with a file-local inline getter for the element's
// index as well 3; the store through a pointer local to the slot-state field 3; both sides indexed `[0]` 3. The
// store's address written from the selection pointer less 0x1c 141 (first +0x51, the flags byte no longer re-read).
// A named copy with one use is always forwarded, so the load does not become a colouring candidate this way. Body
// unchanged.
// M3 lane 15 r228 (reduced-image screen; control 3). Reading: the default arm's object-index load takes EDX where retail
// takes EAX, one step of the rotating registers short after the seat block, and the failed path's jump is laid out
// differently. Retail-style compiled-out checks (an empty `do {} while (false);`, no code of its own) were tried as the
// missing step: one in the else arm of the waiting arm's 0x20 test 3; two of them 3. On the release-result lead (2
// again): one in the else arm 2; that plus one ahead of the 0x1f86a0 call 2; only the one ahead of the call 2; in the
// else arm of the 0x26c compare 2; in the final else of the two arms 2; after the arms 2; at the top of the default arm
// 2; after the seat store 2; else arm and final else together 2; under a clear 0x40 flag 2; under an object index of
// NONE 2. None moves the rotation. Body unchanged.
// AC774 (3, all eight peers match). With the result set before release, slot payload and a common
// waiting and target agreement test 34, separate transfer decisions 240, eligibility by ownership 216,
// missing waiting target straight to failure 3 (+0x174), carrying the specified bit to validation 152.
// One conditional seat write 16, one seat index through both writes and the later search 2. Element
// presence after the seat write or from the inherited index 143 (EAX copy but CL updates the flags),
// the index itself 128, a saved index only on inheritance 128, selected object validity per arm 136.
// NOT kept: the one point at 2 comes from the result order alone.
// M3 lane 2 r235 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the
// release-result lead rebuilt at 2). Reading: the default arm's object-index load is a rotating temporary taken at
// the cursor (EDX) with nothing busy, straight after the waiting arm's seat short (ECX); with the flags byte in a
// local the slot-pointer temporary finds EAX busy (the local holds AL), skips to ECX and moves every later step one
// register on, which is why that form has EAX in the default arm but the waiting arm one register late. Retail so
// needs one more step after the seat short, or EDX busy over the load and store, and nothing in its default arm
// holds EDX. Forms: the waiting arm's 0x20 test given an else arm with a compiled-out report (`__noop` with a
// priority and a text) 3, the same code; that else arm calling an empty file-local inline report 3, the same code;
// the flags byte read into a local ahead of the slot test and used only by the default arm's test 20 (first +0x153),
// only by the waiting arm's test 3 (the same code), by both 20; the slot byte in a named bool ahead of that local
// 20; the default arm written as `else { byte flags = ...; if (!(flags & 0x20)) { ...; flags | 0x29 stored } }` 141
// (first +0x51: AL stays busy over the load, EDX again); `__assume` of a valid joint index ahead of the 0x1f86a0
// call, as a diagnostic only, 228 (first +0x11). Body unchanged.
// F648 on the result-before-release form. Typed slot data with both radii as bounds 146,
// holding the object across the lower or upper bound 146/179, across the slot seat clear 40.
// Rider seat through the enclosing record 2, held as a patch. Only the result order gains.
// Lower radius between read and copy through the selection or its enclosing record 141/141,
// empty seat through the selection 141. Far radius between read and copy in the original
// views 6, EAX then AL but the far store comes first. Target bit before the copy with the
// other two bits together or apart 150/150, all three apart through the selection 141.
// M3 lane 16 r277 (reduced-image screens with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). A
// forced-ranking search over 12 register picks of the coloured values (the seat, the element index, a seat temporary)
// found nothing below 3 (best 27): the EDX copy is a rotating temporary, not a coloured value. Forms: the waiting arm's
// seat read through the head's `unit` local looked up again 3 (same code); the actor pointer as a pointer to const 3
// (same code); the loop's element as a pointer to const 3 (same code); the fallback's element index assigned inside its
// `!= NONE` test 3 (same code); the waiting arm's 0x40 bit stored ahead of the root object store 126 (874 B, first
// +0x51). Body unchanged.
// andrewnakas lane HN (reduced image on EE's j14 form, 2; forced builds with the setter gate opened at the previous
// function). The remaining +0x1ca default-arm object-index load is one scratch-cursor decision: the back end hands
// scratch temps to eax, ecx, edx in turn (one cursor per function, busy registers skipped); in the waiting arm the
// picks run cl (bit 6), edx (0x26c load), eax (idx*3 lea), ecx (table), edx (data), eax (object pointer), ecx (seat
// short), so the object index takes edx with nothing busy where retail has eax. Setting the cursor to eax at that
// pick gives a byte MATCH on j14 (on main, the same pick moved gives 1, the je left). Retail needs one more cursor
// step between the seat read and the object index, edx busy there, or an eax preference; a step anywhere earlier
// shifts the waiting arm (19). Same code on j14 (2): the seat read through `(short)`, `(word)` or `(short)(long)`
// casts, a long or short local, a unit pointer or unit index local, `object_header_get(..)->object`, braces on the
// inner if; the object index with `(long)` or `(dword)` casts or hoisted into a plain else-block local (sunk again);
// the compare written the other way 4. Body unchanged.
// M3 lane 15 r238 (reduced-image screens with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3). Reading:
// the default arm's flags byte gets AL in the later pass that loads memory operands (first dead register), and both
// 0x20 tests' loads become one `mov al` ahead of the slot test because both successors start with the same load; so
// the only rotating pick in the default arm is the object-index copy, and retail needs one more rotating step between
// the seat short and it. Forms, each a diagnostic: `__assume` that a local copy equals the element's field 229 (+0x11);
// a dead `else if (flags & 0x20)` seat store in the waiting arm's else 3 (removed before allocation, the same code);
// the seat assigned to itself in that else 3 (the same code); the default guard with `&& joint_index != NONE` 128 (866
// B); the default copy as `joint_index != NONE ? ... : NONE` 132 (871 B). Permuter on HEAD (reduced image, annealing,
// one job, 600 s): 15 tries, best 3. Body unchanged.
// M3 lane 1 r259 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the release-result
// lead rebuilt at 2; every form below is on the lead). A typed object getter taking an index and a type mask, as a
// file-local inline with the mask unused, for the seat only 2, for the head's unit and the seat 2 (same code: an unused constant argument adds no
// rotating temporary); the 0x26c compare through a fresh actor lookup 177 (874 B, first +0xc: the pool is re-read
// after the calls), the seat's unit through a fresh actor lookup 176 (874 B); the state and selection declared ahead
// of the actor and unit 18 (first +0xc). Body unchanged.
// M3 lane 15 r242 (reduced-image screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the
// default arm's object store through the selection view 141 (first +0x51); the two arms swapped with both tests negated
// (default arm first) 34 (+0x16e); the fallback's result assigned straight to `joint_index` with no element-index local
// 162 (+0x51); the default arm as a plain `else` holding its own test 3 (same code); the waiting arm's seat read through
// a named unit pointer in its own braces 3 (same code). Body unchanged.
// M3 lane 1 r261 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the waiting and
// default arms as a `switch` on the slot's waiting byte, the waiting arm under `default:` first 3, the default arm under
// `case false:` first 3 (both the same code as the if/else: the arm order follows the tests, not the labels); the
// post-arm test (the 0x20 bit, both object indices and the 0x1ba990 call) as a file-local inline predicate taking the
// actor index, the selection and the element 165 (805 B, first +0x51: the predicate stays a call); that test held in
// a named bool first 3 (same code); written positively with an empty then-arm and the failure in its else 3 (same
// code). Body unchanged.
// M3 lane 1 r262 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3, the release-result
// lead rebuilt at 2). Allocation reading: the default arm's object-index load is scratch pick 20 of 34, taken by
// rotation (EDX) right after the seat short (ECX); when the value stays a named local across a store it is no scratch
// pick at all but a coloured value, takes EAX (the first free register) as retail does, and the picks after it come
// out as on main (the join's far radius then takes EDX by rotation instead of by preference). So retail's EAX fits a
// value that is not folded back into its store. Forms: the object index named with the far radius stored between its
// read and its copy 6 (EAX, the far store first); the seat's NONE stored between them 7 (EAX, the seat store ahead of
// the copy); that with the seat's NONE stored again in its own place 3 (the first store goes as dead before the value
// is kept: main's code); the object index named at the top of the joint block, ahead of the slot test 146 (862 B,
// first +0x51: it is loaded ahead of the test and the loop's registers change); named in the default arm with a NONE
// test of it going to the failed path 130 (870 B, +0x51); the slot's timer cleared between the read and the copy 142
// (865 B, +0x51). A forced-ranking search over 24 alias, last-use and cut decisions on the lead found none below 2.
// Body unchanged.
// M3 lane 1 r263 (fast screen; control 3). Allocation reading: the default arm's object-index load is scratch
// temporary 20 of 34; the picks after it (the radii, the far radius, the post-arm shift) are preferred or find EAX
// busy, so retail differs from this build only at that one pick: it needs the cursor one step on, EDX busy over the
// load, or the load bound to EAX. Forms: the element's object index bound to a `long const &` and copied 3 (same
// code); the selection's object field through a `long &` 3 (same code); the default arm's flags update through a
// `byte &` 122 (first +0x51: the loop's flag tests change); the waiting arm's seat read through a const reference to
// the rider object in its own braces 3 (same code); the slot byte tested as the state's byte member 3 (same code).
// Body unchanged.
// M3 lane 1 r265 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the waiting arm's
// seat store through a file-local inline setter taking the seat by `short const &` 3; the seat stored through a `short
// &` bound to the selection's seat field in the inner block 3; the seat read through a file-local inline getter
// returning `short const &` to the unit's seat field 3; the joint index typed `dword` 3; no slot-state local, every
// use through the slot cast 3 (the same code each). Body unchanged.
// M3 lane 1 r266 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3): the head's
// `unit` local assigned again for the waiting arm's seat read 3; the bit-6 store as `!!(flags & 0x40)` 3; the element
// looked up separately in each arm of the slot test 145 (874 B, first +0x51); the failed path as `if (joint_index ==
// NONE) result = joint_index; else { the 0x26ee40 call; result = NONE; }` 3 (same code: that jump still goes to the
// NONE exit); the default arm's copy read through a fresh element lookup 120 (867 B, first +0x51). Body unchanged.
// M3 lane 1 r267 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3; the match-only lead
// (the failed block setting the result to the joint index first and clearing it only inside the `if` that releases
// the slot) rebuilt at 2). On that lead, each 2 with the lead's code: the waiting arm's 0x20 test given an else arm
// that tests a global flag with an empty body; one `long` declared in the joint block for the vehicle index in both
// arms (the root-vehicle call's result in the waiting arm, the element's object index in the default arm, each stored
// from it); the fallback (the 0x26e940 call, the slot's byte and element index stores) as a file-local inline taking
// the actor index and the slot state and returning the element index; the join's selected object index read once into
// a named local for its NONE test and the 0x1ba990 argument, the 0x20 test as its own `if` ahead of it; a joint-block
// `long` for the object index, assigned and copied in the default arm only. Body unchanged.
// M3 lane 1 r268 (fast screen with 0x1b8c80, 0x1ba990 and 0x1b9e70, all MATCH each run; control 3; the match-only lead
// of r267 rebuilt at 2, every form below on it): the waiting arm's rider object tested for NULL ahead of its seat 142
// (874 B, first +0x51: the test stays); the default selection copied whole, changed and stored back 220 (931 B, first
// +0x2); the waiting arm's 0x26c compare negated with an empty then-arm 2; the default flags as `(flags & ~0x29) | 0x29`
// 2 (both the lead's code); the near radius stored ahead of the object index, read through a pointer to the element's
// field, 141 (861 B, first +0x51). Body unchanged.
// M3 lane 1 r271 (53 trials; fast screen with the neighbours, MATCH each run; control 3): two changes together match
// all 861 bytes with nothing lost in the full check, and the form is not kept. (1) The failed path sets the result to
// the joint index first and clears it only where it releases the slot: alone 2, the result order already listed above.
// (2) The default arm takes the element's object index and the address of the slot's selection from an inline with this
// one caller, which returns both in a two-member record by value, and stores its five fields through that copy: alone
// 1. The record is a copy of a pointer and an index made only so that the object index becomes a value of its own and
// takes EAX, as retail has it, where the plain read is a scratch temporary and takes EDX; the matched callbacks that
// write the same five fields (0x1b9640, 0x1b9890, 0x1b99d0) and 0x1ba5c0 stop matching when they use it, so nothing
// else in the file backs it. Beside it: the pair built in place with no helper 7; its selection used for the near
// radius only 2, for the flags or the far radius only 120; the slot state in place of the selection 37; the object
// index alone 2; the object index with the seat index 128 (as a long 29), with the near radius 140, with the flags 123;
// the five stores in an inline taking the pair 163, by reference 152. What is wanted is a plain form in which the
// default arm's object index is held as a value before the first store. Body unchanged at 3.
// @retail 0x1ba090
long __stdcall function_1ba090(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_object_view *unit = object_get(actor->unknown018);
    s_slot_4c *state = (s_slot_4c *)slot;
    s_seat_selection *selection = (s_seat_selection *)&state->unknown1c;
    long result = NONE;
    if (unit->parent_index == NONE)
    {
        long joint_index = NONE;
        s_slot_entry_iterator iterator;
        iterator.actor_index = actor_index;
        iterator.reference.unknown2 = 0x4c;
        iterator.reference.unknown0 = NONE;
        s_slot_memory_entry *entry;
        while ((entry = function_26f0c0(&iterator)) != NULL)
        {
            s_4c_element *element = (s_4c_element *)element_502424_get(entry->unknown4);
            bool accept = (selection->flags & 0x20) && function_baf40(element->object_index) == function_baf40(selection->object_index);
            if (element->unknown86)
            {
                if (!(selection->flags & 0x40))
                    accept = false;
            }
            else if (!(selection->flags & 0x20))
                accept = true;
            if (accept)
            {
                if (function_26ecc0(actor_index, iterator.reference.unknown0, (s_joint_behavior_state *)slot))
                {
                    joint_index = entry->unknown4;
                    break;
                }
            }
            else
                joint_decline(actor_index, iterator.reference.unknown0);
        }
        if (joint_index == NONE)
        {
            long element_index = function_26e940(actor_index);
            if (element_index != NONE)
            {
                *((bool *)slot + 0xc) = true;
                state->element_index = element_index;
            }
            joint_index = element_index;
        }
        if (joint_index != NONE)
        {
            s_4c_element *element = (s_4c_element *)element_502424_get(joint_index);
            if (*((bool *)slot + 0xc))
            {
                if (selection->flags & 0x20)
                {
                    element->object_index = function_1b8c80(selection->object_index);
                    element->unknown86 = ((selection->flags >> 6) & 1) != 0;
                    if (actor->unknown26c == selection->object_index)
                        selection->seat_index = object_get(actor->unknown018)->unknown1fc;
                }
            }
            else if (!(selection->flags & 0x20))
            {
                state->unknown1c = element->object_index;
                selection->near_radius = 11.0f;
                selection->seat_index = NONE;
                selection->far_radius = 14.0f;
                selection->flags |= 0x29;
            }
            if (!(selection->flags & 0x20) || selection->object_index == NONE || element->object_index == NONE ||
                !function_1ba990(actor_index, selection->object_index, ((selection->flags >> 6) & 1) != 0, selection->near_radius, selection->far_radius, false))
                goto failed;
            if (function_2676d0(actor_index) && function_1e2030(actor_index))
            {
                selection->seat_index = NONE;
                element->unknown85 = true;
            }
            else
            {
                if (!function_1b9e70(actor_index, selection, true, element, 0) || selection->object_index == NONE || selection->seat_index == NONE)
                    goto failed;
                s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_4e3b44[object_get(selection->object_index)->tag_index & 0xffff].bytes;
                s_vehicle_seat_definition *seat = &definition->seats[selection->seat_index];
                if (actor->unknown26c == NONE)
                {
                    if (TEST_FIELD_BIT(seat->flags.bit2)) function_1fb7e0(0x65, actor_index, 0, selection->object_index, NONE);
                    else if (TEST_FIELD_BIT(seat->flags.bit3)) function_1fb7e0(0x67, actor_index, 0, selection->object_index, NONE);
                    else function_1fb7e0(0x68, actor_index, 0, selection->object_index, NONE);
                    function_f5d10(selection->object_index, selection->seat_index, true);
                }
            }
            function_1f86a0(actor_index);
            state->unknown24 = 0;
        }
        result = joint_index;
        goto done;
failed:
        if (joint_index != NONE)
            function_26ee40((s_joint_behavior_state *)slot);
        result = NONE;
    }
done:
    return result;
}


#include "unit_requests.h"
struct s_unit_child_iterator
{
    long object_index;
    long unit_index;
    short seat_index;
    long next_index;
};
struct s_damage_object;
s_damage_object *function_d05c0(s_unit_child_iterator *iterator);
void function_1e3400(long actor_index, short squad_index);
void function_201ad0(long squad_index, long object_index);

// @retail 0x1bb570
void __stdcall function_1bb570(long vehicle_index, long actor_index)
{
    if (g_4f55d0->active)
    {
        s_actor_view *actor = actor_get(actor_index);
        bool driver = *(long *)((byte *)object_get(vehicle_index) + 0x248) == actor->unknown018;
        if (*((bool *)actor + 0x3c))
            *((bool *)actor + 0x3c) = false;
        else if (actor->unknown030 != NONE)
            *(long *)((byte *)actor + 0x28) = actor->unknown030;
        long root_vehicle = vehicle_index;
        long root_index = function_baf40(root_vehicle);
        if (g_4e0300->data[(root_index & 0xffff) * 12 + 3] == 1)
            root_vehicle = root_index;
        byte *vehicle = (byte *)object_get(root_vehicle);
        if (actor->unknown030 != *(long *)(vehicle + 0x3a0))
        {
            if (!driver && *(long *)(vehicle + 0x248) == NONE)
                goto event;
            byte *squad = NULL;
            if (*(long *)(vehicle + 0x3a0) != NONE)
                squad = g_51e9d8->data + (*(long *)(vehicle + 0x3a0) & 0xffff) * 0x98;
            if (squad && !function_1df560(*(signed char *)(squad + 0x76), actor->unknown024))
                function_1e3400(actor_index, *(word *)(vehicle + 0x3a0));
            else if (driver)
            {
                if (actor->unknown030 == NONE && *(long *)((byte *)actor + 0x28) != NONE)
                    function_1e3400(actor_index, *(word *)((byte *)actor + 0x28));
                if (actor->unknown030 != NONE)
                    function_201ad0(actor->unknown030, root_vehicle);
            }
            else
            {
                byte *local_11eac6 = (byte *)object_get(*(long *)(vehicle + 0x248));
                if (*(long *)(local_11eac6 + 0x13c) != NONE && !team_is_enemy(actor->unknown024, 1))
                    goto event;
                if (!squad)
                    function_1e3400(actor_index, NONE);
                else
                {
                    s_slot_object_view *unit = object_get(actor->unknown018);
                    s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_4e3b44[object_get(*(long *)((byte *)unit + 0x14))->tag_index & 0xffff].bytes;
                    if (!TEST_FIELD_BIT(definition->seats[unit->unknown1fc].flags.bit11))
                    {
                        function_e68c0(actor->unknown018, 0x1d);
                        goto done;
                    }
                }
                goto event;
            }
        }
        if (driver)
        {
            s_object_seat seats[0x40];
            long previous = NONE;
            short seat_count = function_c8b80(root_vehicle, seats, 0x40);
            for (short i = 0; i < seat_count; ++i)
            {
                if (seats[i].object_index != previous)
                {
                    previous = seats[i].object_index;
                    s_unit_child_iterator iterator;
                    iterator.object_index = previous;
                    iterator.unit_index = NONE;
                    iterator.seat_index = NONE;
                    iterator.next_index = *(long *)((byte *)object_get(previous) + 0x10);
                    byte *unit;
                    while ((unit = (byte *)function_d05c0(&iterator)) != NULL)
                    {
                        if (*(long *)(unit + 0x12c) != NONE && *(long *)(unit + 0x12c) != actor_index && *(short *)(unit + 0x1fc) != NONE)
                        {
                            s_actor_view *other = actor_get(*(long *)(unit + 0x12c));
                            if (function_1df560(other->unknown024, actor->unknown024))
                                function_e68c0(iterator.unit_index, 0x1d);
                            else if (other->unknown030 != actor->unknown030)
                                function_1e3400(*(long *)(unit + 0x12c), (word)actor->unknown030);
                        }
                    }
                }
            }
        }
event:
        {
            s_slot_object_view *unit = object_get(actor->unknown018);
            if (unit->unknown1fc != NONE)
            {
                s_vehicle_tag_view *definition = (s_vehicle_tag_view *)g_4e3b44[*(long *)vehicle & 0xffff].bytes;
                if (!TEST_FIELD_BIT(definition->seats[unit->unknown1fc].flags.bit11))
                    function_1fb7e0(0x66, actor_index, 0, root_vehicle, NONE);
            }
        }
done:
        actor->unknown2e8 = NONE;
        actor->unknown2ec = NONE;
        *(short *)actor->unknown2ee = NONE;
        actor->unknown2f0 = false;
        *(short *)((byte *)actor + 0x2f4) = (short)real_to_long((real)g_510c54->field_2_3 * 10.0f);
        actor = actor_get(actor_index);
        *((bool *)actor + 0x5d4) = false;
        *(dword *)((byte *)actor + 0x810) &= ~1;
    }
}

struct joint_state;
long joint_count_invited_participants(joint_state const *arg_0);
bool __stdcall function_1badc0(long arg_0, long arg_1, point3f const *arg_2,
    s_type_c3b527 *arg_3, long *arg_4, bool arg_5, bool *arg_6);
real function_1f8940(long arg_0);
bool function_1f8660(long arg_0);

// @retail 0x1ba5c0
bool __stdcall function_1ba5c0(long arg_0, s_slot *arg_1, long arg_2)
{
    s_actor_view *local_0 = actor_get(arg_0);
    s_seat_selection *local_2 = (s_seat_selection *)((byte *)arg_1 + 0x1c);
    s_4c_element *local_3 = (s_4c_element *)arg_2;
    volatile bool local_4 = true;
    if (local_2->object_index == NONE || local_3->object_index == NONE)
    {
        local_4 = false;
        return local_4;
    }
    if (local_0->unknown26c != NONE || (local_2->flags & 2))
        return local_4;
    if (*(short *)((byte *)local_3 + 2) <= 0 &&
        (short)joint_count_invited_participants((joint_state *)local_3) != 0)
        return local_4;
    if (*((byte *)local_0 + 0x5d8) || !function_1b90b0(arg_0, local_3->object_index) ||
        !function_1ba990(arg_0, local_3->object_index, !(local_2->flags & 1),
            ((s_slot_4c *)((byte *)local_2 - 0x1c))->unknown28, ((s_slot_4c *)((byte *)local_2 - 0x1c))->unknown2c, true))
    {
        local_4 = false;
        return local_4;
    }
    s_seat_approach_result local_5;
    if (!function_1b9e70(arg_0, local_2, false, local_3, &local_5))
    {
        local_4 = false;
        return local_4;
    }
    function_f5d10(local_2->object_index, local_2->seat_index, true);
    ((s_slot_4c *)((byte *)local_2 - 0x1c))->point = *(point3f *)&local_5.direction;
    if (local_5.approaching)
    {
        ++*(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30);
        if ((real)*(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30) * g_510c54->rate >= 1.0f)
            goto submit_request;
    }
    else
        *(short *)((byte *)((s_slot_4c *)((byte *)local_2 - 0x1c)) + 0x30) = 0;
    if (local_5.close && local_5.facing)
    {
submit_request:
        s_unit_request local_7;
        local_7.type = 0x1c;
        local_7.type1c.object_index = local_2->object_index;
        local_7.type1c.seat_index = local_2->seat_index;
        local_7.type1c.unknowna = false;
        local_7.type1c.unknownb = false;
        local_4 = function_e6900(local_0->unknown018, &local_7);
    }
    else if (local_5.close)
        function_1f86a0(arg_0);
    else if (local_0->unknown040)
    {
        s_type_c3b527 local_8;
        long local_9;
        bool local_10;
        bool local_14;
        if (!function_1badc0(arg_0, local_2->object_index, &local_5.point,
            &local_8, &local_9, false, &local_10))
            goto reset_attempts;
        local_14 = function_1f4460(arg_0, &local_8, local_9,
            local_10 ? NONE : local_2->object_index, false);
        local_4 = local_14;
        if (local_14)
        {
reset_attempts:
            local_2->unknown7 = 0;
        }
        else
        {
            ++local_2->unknown7;
            short local_11 = (local_2->flags & 1) ? 5 : 50;
            if ((short)local_2->unknown7 > local_11)
            {
                local_4 = false;
                actor_get(arg_0)->unknown040 = false;
            }
            else
                local_4 = true;
        }
    }
    bool local_12;
    if (function_1f8660(arg_0))
    {
        local_12 = 1.0f > function_1f8940(arg_0);
        if (local_12)
            local_2->flags |= 4;
        else
            local_2->flags &= ~4;
        return local_4;
    }
    else
    {
        vector3f local_13;
        vector3d_from_points3d(&local_0->position, &local_5.point, &local_13);
        real square = local_13.k * local_13.k;
        square += local_13.i * local_13.i;
        square += local_13.j * local_13.j;
        local_12 = 1.0f > square;
    }
    if (local_12)
        local_2->flags |= 4;
    else
        local_2->flags &= ~4;
    return local_4;
}
