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

/* takes a vehicle as the slot's selected object, no seat yet, between the two radii */
static inline void slot_vehicle_select(s_slot *slot, long vehicle_index, real near_radius, real far_radius)
{
	s_seat_selection *selection = (s_seat_selection *)&((s_slot_4c *)slot)->unknown1c;

	selection->near_radius = near_radius;
	selection->seat_index = NONE;
	selection->far_radius = far_radius;
	selection->object_index = vehicle_index;
	selection->flags |= 0x29;
}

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

// Matches retail. The slot is read ahead of the test on the actor (0x1ba8cd), as in 0x1b3600, 0x1be6e0 and 0x1bfb10;
// slot_state_get's test for a missing slot leaves no code. The order of the four locals is needed for the match.
// @retail 0x1ba8c0
void __stdcall function_1ba8c0(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	long absolute_index = actor_index & 0xffff;
	s_actor_view *actors = (s_actor_view *)g_4f55f0->data;
	s_slot_4c *state = (s_slot_4c *)slot_state_get(slot);
	s_actor_view *actor = &actors[absolute_index];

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
					slot_vehicle_select(slot, selected, range_low, range_high);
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
				slot_vehicle_select(slot, vehicle_index, near_radius, far_radius);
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
			long prop_index = function_25d810(actor->unknown2e8, actor_index, true);

			if (prop_index != NONE && prop_node_get(prop_index)->unknown24 < 1)
				function_25c230(actor_index, prop_index, 3);
			slot_vehicle_select(slot, actor->unknown2e8, 20.0f, 24.0f);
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
s_slot_handler_2x_6c g_47e9d0 =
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
	1, 10, 1.5f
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

// MATCH (was 3). Two changes together: the default arm sets its selection through slot_vehicle_select, and the failed
// path starts from the joint index and clears it only where it releases the slot (alone 2; without it 1, the jump past
// the release). Retail's default arm copies the object index through EAX, where a plain copy written first in the arm
// is a scratch register that comes out as EDX. In the inline the index is read before the radius and seat stores and
// stored after them, so it is held as a value, and the scheduler moves its store back to the front. Of the orders
// measured, only near radius, seat, far radius, object, flags matches at all four places that write these fields
// (0x1b9640, 0x1b9890, 0x1b99d0 and here); matched 0x1bc850, in another file, writes them in that order too. It is
// not a symbol count: the stores written out here through a second selection pointer, the index read first and the
// near radius or the seat stored ahead of it, match as well. The earlier trial notes are in git history.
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
                slot_vehicle_select(slot, element->object_index, 11.0f, 14.0f);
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
        result = joint_index;
        if (joint_index != NONE)
        {
            function_26ee40((s_joint_behavior_state *)slot);
            result = NONE;
        }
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
