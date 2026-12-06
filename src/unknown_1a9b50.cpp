#include <string.h>
// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1A9B50.CPP: the slot handlers of types 0x42, 0x18, 0x19, 0x10 and
   0x11 (0x47f7f0, 0x47da7c..0x47db48) */

#include "unknown_11c920.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "vector_products.h"

/* the actor's tag entry function_1e4f90 returns (0x40 bytes) */
struct s_actor_tag_entry
{
	byte flags;
	byte unknown01[3];
	real unknown04;
	real unknown08;
	real unknown0c;
	byte unknown10[0x18 - 0x10];
	real unknown18;
	real unknown1c;
	real unknown20;
	real unknown24;
	byte unknown28[0x34 - 0x28];
	real unknown34;
	byte unknown38[0x40 - 0x38];
};

/* the state of the slots of types 0x10 and 0x11 */
struct s_slot_10
{
	s_slot_header header;
	long time;
	short next_type;
	bool unknown12;
	byte unknown13[0x17 - 0x13];
	bool unknown17;
	bool unknown18;
	byte unknown19;
	short unknown1a;
	s_type_c3b527 unknown1c;
	byte unknown2c[0x40 - 0x2c];
};

struct s_prop_datum_view
{
	byte unknown00[0x27];
	char unknown27;
	real unknown28;
	byte unknown2c[0x3c - 0x2c];
};

struct s_prop_state_64
{
	byte unknown00[0x64];
	bool unknown64;
};

real function_259a0(dword *seed);
void *function_1e4f90(long actor_index);
real function_1c9ee0(real fraction);
bool __stdcall function_1aa750(long actor_index, s_slot *slot, bool flag);
short __stdcall function_1a9ec0(long actor_index);
bool __stdcall function_1aa0d0(long arg_0, s_slot *arg_1);
bool __stdcall function_1aab50(long arg_0, s_slot *arg_1);
void __stdcall function_1c04c0(long actor_index, s_slot *slot);

static inline bool actor_function_50c(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	return actor->unknown50c && actor->unknown504 == 1;
}

/* ---- slot type 0x42 ---- */

// @retail 0x1a9b50
short __stdcall function_1a9b50(long actor_index, s_slot *slot)
{
	function_1e4650(actor_index, true);
	return g_46fbe4;
}

/* ---- slot type 0x18 ---- */

// @retail 0x1a9bc0
short __stdcall function_1a9bc0(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown07c != NONE)
	{
		long other_index = element_502420_get(actor->unknown07c)->first_actor_index;
		s_actor_view *other;
		do
		{
			if (other_index == NONE)
			{
				function_1e4650(actor_index, true);
				break;
			}
			other = actor_get(other_index);
			other_index = other->next_index;
		} while (other == actor || other->unknown004 != actor->unknown004);
	}
	return g_46fbe4;
}

/* ---- slot type 0x19 ---- */

// @retail 0x1a9c50
short __stdcall function_1a9c50(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown358 != 0 && actor->unknown35e)
	{
		function_1e4650(actor_index, true);
		if (!actor->unknown226)
		{
			dword *seed = &g_4e7408->unknown0;
			*seed = 1664525 * *seed + 1013904223;
			if (0.5f > (real)(*seed >> 16) * (1.f / 65535.f))
				actor->unknown226 = true;
		}
	}
	return g_46fbe4;
}

/* ---- slot types 0x10 and 0x11 ---- */

// @retail 0x1a9cf0
short __stdcall function_1a9cf0(long actor_index, s_slot *slot, bool active)
{
	short result = g_46fbe8;
	s_slot_10 *state = (s_slot_10 *)slot;
	short type = state->next_type;

	if (type >= 0 && type < k_slot_type_count)
	{
		s_slot_handler *handler = g_46eeb8[type];
		if (handler->unknown8 != g_46f348 &&
			(handler->mask & g_4ee4ec) == g_4ee4ec &&
			(g_557c40[type >> 5] & (1 << (type & 31))) != 0)
		{
			result = state->next_type;
			if (result != g_46fbe8)
				goto local_0;
		}
	}
	if (g_46eeb8[state->header.type]->unknown8 == g_46f348 || state->unknown12)
		result = g_46fbe4;
local_0:
	return result;
}

void function_1f86a0(long index);
byte function_1f8640(long index);
bool __stdcall function_1f4280(long actor_index);
void function_265c30(long prop_index, long actor_index, bool unknown);

/* stops the actor's prop approach once the prop is out of reach */
// @retail 0x1a9d80
void function_1a9d80(long actor_index, real distance, bool *approaching, bool *stopped)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->unknown007 && actor->unknown040)
	{
		*stopped = false;
		if (*approaching)
		{
			function_1f86a0(actor_index);
			if (!function_1f4810(actor_index, actor->prop_index, distance, 1))
			{
				*stopped = true;
				*approaching = false;
				function_1f4280(actor_index);
				actor_get(actor_index)->unknown040 = false;
			}
		}
	}
}

// @retail 0x1a9e00
void function_1a9e00(long actor_index, real distance, bool force)
{
	if (function_1e2030(actor_index))
	{
		s_actor_view *actor = actor_get(actor_index);

		if (!actor->unknown007 && actor->unknown040)
		{
			long prop_index = actor->prop_index;

			if (prop_index != NONE)
			{
				short *view = (short *)function_25d700(prop_index);

				if (view && *view >= 6)
				{
					bool close = false;

					if (prop_node_get(prop_index)->unknown28 > distance &&
						(force || !function_1f8640(actor_index) || actor->unknown524 > distance))
					{
						close = true;
					}
					function_265c30(prop_index, actor_index, close);
				}
			}
		}
	}
}
// @retail 0x1aa6e0
void __stdcall function_1aa6e0(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->unknown41c = 4;
	actor->unknown420 = 2;
	s_actor_view *local_0 = actor_get(actor_index);
	if (local_0->unknown50c)
	{
		if (local_0->unknown504 == 1)
		{
			actor->unknown3e0 = 0;
			actor->unknown44d = true;
		}
		else
			actor->unknown3e0 = 0;
	}
	else
		actor->unknown3e0 = 0;
}

// @retail 0x1aa990
bool __stdcall function_1aa990(long actor_index, s_slot *slot)
{
	bool result = false;

	if (!actor_get(actor_index)->unknown264)
	{
		result = function_1aa750(actor_index, slot, false);
		if (result)
		{
			s_actor_tag_entry *entry = (s_actor_tag_entry *)function_1e4f90(actor_index);
			if (entry && (entry->flags & 2))
				function_1e4650(actor_index, true);
		}
	}
	return result;
}

// @retail 0x1aa9f0
short __stdcall function_1aa9f0(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ai_object *unit = ai_object_get(actor->unknown018);
	s_actor_tag_entry *entry = (s_actor_tag_entry *)function_1e4f90(actor_index);
	short result = 0;

	if (!(unit->flags19 & 1) && entry && actor->prop_index != NONE &&
		entry->unknown24 >= g_45dbd8 && !actor->unknown229 &&
		(actor->times[4] == NONE || (real)(g_510c54->game_time - actor->times[4]) * g_510c54->rate > entry->unknown34))
	{
		long unit_index = actor->unknown018;
		if (!function_110ab0(unit_index))
		{
			s_prop_datum_view *prop = (s_prop_datum_view *)prop_node_get(actor->prop_index);
			s_prop_state_64 *state = (s_prop_state_64 *)function_25d690((s_prop_datum *)prop);
			if (prop->unknown27 >= 1)
			{
				if ((state->unknown64 || prop->unknown28 > entry->unknown1c) && entry->unknown20 > prop->unknown28)
				{
					if (state->unknown64 && !function_1e2030(actor_index))
						result = 4;
					else if (function_1c9ee0(entry->unknown24) > function_259a0(&g_4e7408->unknown0))
						result = 3;
				}
			}
		}
	}
	return result;
}

// @retail 0x1ab2c0
void __stdcall function_1ab2c0(long actor_index, s_slot *slot)
{
	s_slot_10 *state = (s_slot_10 *)slot;

	if (state->unknown17 && !state->unknown12 && !actor_get(actor_index)->unknown264)
		state->unknown1a++;
}

// @retail 0x1ab300
void __stdcall function_1ab300(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_10 *state = (s_slot_10 *)slot;

	function_1aa6e0(actor_index, slot);
	if (state->unknown18)
	{
		actor->unknown464 = true;
		actor->unknown465 = true;
		actor->unknown466 = true;
		((dword *)&actor->unknown468)[0] = ((dword *)&state->unknown1c)[0];
		((dword *)&actor->unknown468)[1] = ((dword *)&state->unknown1c)[1];
		((dword *)&actor->unknown468)[2] = ((dword *)&state->unknown1c)[2];
		((dword *)&actor->unknown468)[3] = ((dword *)&state->unknown1c)[3];
		state->unknown17 = true;
		state->unknown18 = false;
		state->unknown1a = 0;
	}
}

// @retail 0x1ab380
bool __stdcall function_1ab380(long actor_index, s_slot *slot)
{
	return function_1aa750(actor_index, slot, true);
}

// @retail 0x1ab3a0
void __stdcall function_1ab3a0(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->times[4] = g_510c54->game_time;
}

/* ---- the handlers ---- */

long g_470b54 = 0x7e0;

// retail sets mask at start-up (0x378570) from the constant at 0x470b54
s_slot_handler_0 g_47f7f0 =
{
	0x42, 0, 0, -2, 0, function_1a9b50
};
static c_slot_mask_initializer initialize_mask_47f7f0(g_47f7f0.mask, g_470b54);

s_slot_handler_0 g_47da7c =
{
	0x18, 0, 0x7ff, -2, 0, function_1a9bc0
};

s_slot_handler_0 g_47da90 =
{
	0x19, 0, 0x7ff, -2, 0, function_1a9c50
};

// retail sets mask at start-up (0x3779e0) from the constant at 0x46f3b4
s_slot_handler_2 g_47daa8 =
{
	{
		0x10, 2, 0x7c0, -2, 0,
		function_1a9ec0, function_1a9cf0, function_1aa990, function_1c04c0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)function_1aa0d0, 0, function_1aa6e0
};

// retail sets mask at start-up (0x3779f0) from the constant at 0x46f3b8
s_slot_handler_2 g_47daf8 =
{
	{
		0x11, 2, 0x7c0, -2, 0,
		function_1aa9f0, function_1a9cf0, function_1ab380, function_1ab3a0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)function_1aab50, function_1ab2c0, function_1ab300
};

struct s_1aa0d0
{
	byte field_0[0xc];
	long field_c;
	short field_10;
	bool field_12;
	bool field_13;
	bool field_14;
	char field_15;
	bool field_16;
	bool field_17;
	bool field_18;
	byte field_19;
	short field_1a;
	point2f field_1c;
	real field_24;
	real field_28;
	bool field_2c;
	bool field_2d;
	bool field_2e;
	byte field_2f;
	short field_30;
	short field_32;
	real field_34;
	real field_38;
	byte field_3c[4];
};

struct s_1aa0d1
{
	byte field_0[0xc];
	real field_c;
	real field_10;
	real field_14;
};

struct s_1aa0d2
{
	byte field_0[4];
	point3f field_4;
	byte field_10[0x1c - 0x10];
	vector3f field_1c;
};

bool function_10f340(long arg_0, long arg_1, long arg_2);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long function_1469f0(real arg_0);
real function_30bf0(vector3f *arg_0);
real normalize2d(point2f *arg_0);
extern point2f *g_468778;

// score 280 (was 389): one note (the m3 lane 13 r154 lines at its end give the current state). Earlier 375 (was 375): Frame 0x40 agrees. The actor loads after the settings call, and actor, settings and prop homes still differ.
// Frame 0x40 agrees. The optional prop spills into the second argument home.
// Earlier at 389 (was 389; 407 before m3 lane 2 r125; stacked header merged in m3 lane 16 r172): Frame 0x40 agrees. The optional prop spills into the second argument home.
// Earlier 375 (was 375): The actor loaded after the settings call, with different actor, settings and prop homes.
// Earlier score 375 (was 375): Frame 0x40 agrees. The actor table loads late and the actor, settings and prop homes differ.
// MiniMax C (11-19): no new form, no lower score (375): retail loads the actor table before the register saves, keeps the actor block in EBP across the call to 0x1e4f90 and the settings pointer in ESI, while this build calls 0x1e4f90 first, keeps the actor in EBX and the settings in EBP; the result declared after the three lookups measures 409 and the actor-first order 413, so the body stands.
// Earlier 375 (was 375): Frame 0x40 agrees. The actor table loads late and the actor, settings and prop homes differ.
// Earlier: Frame 0x40 agrees; early actor/settings/prop carriers and prediction homes remain.
// MiniMax B (11-18): no new form, no lower score (375): the direct final return (true in the tail, false after the
// entry test) drops 32 bytes and measures 440, and the actor-first body with that return measures 393 (listed), so the
// actor's table entry stays in ebx and the settings pointer in esi where retail holds the actor in ebp and the slot in esi.
// MiniMax S (11-16): no new form, no lower score (375); the actor looked up before the settings call measures 413 and the result byte replaced by the returned expression measures 425; retail holds the actor in ebp across the settings call and the settings pointer in memory, ours the actor in ebx and the settings in esi.
// Earlier at 375 (was 375).
// M3 lane 6 r188 (fast with the file's functions, 0x265d30 and the five callees, control 375; masked diff shows no block-order
// difference, only homes, the planar test pair (retail: an aggregate copy, integer moves) and the result byte): actor first with
// the result returned in the arm plus that aggregate planar copy 408 (1530 B); actor first with the aggregate copy alone 408;
// the prop pointer declared and cleared at the top 394, on the actor-first order 408 (1550 B); original order with the result
// returned in the arm and the aggregate copy 433 (1524 B).
// MiniMax H (11-13): no new form, no lower score (375): the frame agrees (0x40) but retail loads the actor's table
// entry before the settings call and keeps the slot in ebp where ours keeps the entry in ebx after the call, and the
// facing pointer is formed in esi from the view call here and late from eax in retail, which 0x25d740's inlining decides;
// taking the actor view before the settings call, as retail does, measures 413.
// MiniMax B (11-11): no new form, no lower score (375); retail loads the actor table before its register saves,
// keeps arg_0, the actor, the slot and the prop in edi, ebp, esi and ebx and computes the actor's table entry
// before the settings call, where ours keeps that entry in ebx after the call and the slot in ebp; the frame
// itself agrees (0x40), so only the carriers and the prediction homes differ.
// MiniMax G (11-12): no new form, no lower score (375): the frame agrees, but retail still loads the actor table before its register
// saves and holds the actor in ebp, the slot in esi and the prop in ebx, where ours computes the actor's table entry after the settings
// call and keeps the entry in ebx; moving the actor lookup ahead of the settings lookup still regresses (413), as the four entry
// declaration orders recorded below do.
// MiniMax H (11-04): no new form, no lower score; the four orders of the entry declarations (the actor first, the actor and its slot first, the actor second and the slot before the actor) give 413, 413, 375 and 413 against 375.
// b2G walk (r719): every block, field offset, constant and call argument checked against retail 0x1aa0d0-0x1aa6da; no logic or
// precision difference found (float sums in retail's k,j,i order, 0x24590 called, 0x2b400/0x30bf0 results as retail); the 20 matched callees and
// the file's matched siblings still match. What remains is allocation and scheduling only.
// Lane 6 r85: retail returns constants (`mov al, 1` / `xor al, al`, every push at entry, the early tests
// jumping to the false exit); `if (...) return true; ... return false;` without the result byte gives that
// 440 (frame 0x3c); with the actor looked up before the settings call 413 (retail's 0x40 frame and hoisted
// actor-table load; retail then keeps arg_0/actor/slot/prop in edi/ebp/esi/ebx and the settings pointer at
// [esp+0x10] only, ours keeps the settings pointer in esi and the prop in arg_1's home); prop pointer at
// function scope 417; slot pointer declared first 413; early `if (!settings) return false;` 424.
// Earlier at 375 (was 375): frame 0x40 agrees; early actor/settings/prop carriers and prediction scalar homes differ.
// frame 0x40 agrees; actor/settings/prop carriers and prediction homes remain.
// Earlier: frame 0x40 agrees; early actor/settings/prop carriers and prediction scalar homes differ.
// actor-table/result/prop carriers still differ; first
// actor-table/result/prop carriers still differ; first
// prediction loop 391; second prediction loop 391; planar reverse loop 391;
// repeated vector-field access 387; direct final result 379, plain verified.
// Round 290: result after lookups 411; read-only settings pointer 379; payload-only memset 378; native
// planar request workspace 391; byte result 399; actor first with direct final result 413.
// Frame 0x40 agrees; actor/settings/prop carriers differ. Guarded actor lookup
// Earlier at 379 (was 379): Frame 0x40 agrees; actor/settings/prop carriers differ. Guarded actor lookup
// 408; integer clock 413; conditional threshold 389; aggregate request 379; branch-derived
// prediction weight 385 (fast).
// Round 303: entry request 379; entry primary vector 379; sibling secondary vector 379;
// inner threshold 388; entry planar workspace 379. Actor/settings/prop carriers still differ.
// Round 310: eligibility result 432; double clock 413; prop handle snapshot 379;
// read-only prop payload 379; weight after magnitude 379. Early actor/settings/prop homes remain.
// actor/settings/prop carriers differ; request direction at use 379; request
// validity first 379; vector memcpy 379; normalization arm first 379; state interval 379.
// Frame 0x40 agrees; actor/settings/prop homes remain. Slot-first with direct
// Earlier at 379 (was 379): actor/settings/prop carriers differ; request direction at use 379; request
// Earlier at 379 (was 379): Frame 0x40 agrees; actor/settings/prop homes remain. Slot-first with direct
// result 379; unit field pointer 379; external state byte reference 390; position pointer 387;
// velocity pointer 424.
// Round 173: external actor / guarded slot / combined references 379/379/379;
// external facing reference 379; prediction-path velocity reference 395. Frame 0x40 agrees;
// early actor/settings/prop carriers remain. Original body retained.
// frame 0x40 agrees; early actor/settings/prop carriers remain.
// Failure guard with direct result 440; primary components i/j/k 379; earlier normalization
// distance 375 kept (plain); double distance 406; named facing projection 387.
// Early-distance context: distance/weight/time scalar names 375 each; combined scalar names 375; chained defaults 375.
// Distance at common direction scope 410; prediction-default order 375; complete weight result 388.
// Direct parent-to-direction handoff 375; direction after admission 378; named velocity alignment 375;
// branch-derived prop receiver 399; read-only actor 375; final rejection expression 375; nested admission 374; prop result with later direction 404.
// Actor lookup at use 524; velocity/position/both values 405/417/406;
// all projection products 375; products with live actor 516; clock at use 391; products with prediction values 406.
// Target velocity/position/both pointers at prediction 397/377/392; at receiver 434/383/425;
// position/both with separate second time 377/425.
// Earlier at 375 (was 379): frame 0x40 agrees; early actor/settings/prop carriers remain.
// Existing point-difference helper at primary/secondary/both predictions 375/375/375; native predicted
// point at primary/secondary/both 375/375/375; unary planar negation 390; earlier uninitialized
// prediction-time storage 375. Actor/settings/prop carriers remain.
// Native unit/state/rate values 393/405/380f; unit plus state/rate 406/395f;
// state plus rate 403f; all three 401f; actual distance value 403f.
// Early actor acquisition with the new unit/state/rate/all-three/distance values
// 395/424/406/410/410f. All native scalar captures and lookup changes restored.
// Later false default 409; rejected-arm false default 440; admission result 432;
// complete buffer names 375; direction names 375; earlier magnitude storage/name 375/375;
// later default with complete buffer names 409. Early actor/settings/prop homes remain.
// Native memcpy for the facing-test planar initializer 384; with request, actor
// fallback, both, constant fallback, request/constant, both fallbacks and all
// three request transfers 384 each. Original planar transfers restored.
// Round 177: Shared dot at facing/alignment/both/prediction/facing+prediction/alignment+prediction/
// all three 374/377/383/375/374/377/383; all three with opposite helper inputs 383.
// Exact-only grouping forms restored; actor/settings/prop carriers remain.
// Round 341: Successive vector-length storage before prediction, target velocity receiver and actor-first graphs 379/413/394/435; after prediction 379/413/395/437. Original body restored.
// Round 235: Scaled-displacement producers (O original scalar, H shared scale
// output, V native velocity value scaled in place), primary/secondary:
// O/H 389; O/V 420; H/O 389; H/H 403; H/V 448; V/O 406; V/H 406; V/V 376.
// Actor/settings/prop homes remain; original producers, include set and body restored.
// Round 140: One immutable request-distance observation with secondary threshold/shared prediction/native
// result interactions 406/395/440/431/430/421/455/445; original and actor-first lookup under coherent
// inline/noinline/both settings declarations 375/413/375/413/375/413. Both declarations lose matched 0x265d30
// in the calibrated peer image; all observations, vectors, result and declarations restored.
// Round 177: Shared dot at facing/alignment/both/prediction/facing+prediction/alignment+prediction/
// all three 374/377/383/375/374/377/383; all three with opposite helper inputs 383.
// Exact-only grouping forms restored; actor/settings/prop carriers remain.
// Round 158: Complete facing/alignment/prediction product operands commuted independently, in pairs, all
// three, then with both full prediction producers. Scores [375, 375, 375, 375, 375, 375, 375, 375]. Original
// executable body restored.
// Round 184: native admission/active/request byte fields, all seven nonempty
// groups, and the unsigned bounded request discriminator 375 each. Original
// Boolean fields, output-pointer contracts and request discriminator restored.
// Round 226: complete settings native/memcpy values with bool/byte result, original/actor-first
// acquisition 441, 441, 413, 413, 422, 422, 394, 394. All restored; frame and early carrier homes remain.
// Round 217: Prop-state inline/noinline, prop-view inline/noinline, both inline/noinline
// boundaries 375/375/375/375/375/375; state/both inline with actor-first acquisition 413/413
// fast. Original declarations, acquisitions, pointer homes and complete body restored.
// Round 205: Complete settings/state/direction getter receiver masks 1/2/3/4/5/6/7
// 433/487/516/506/574/663/657; all with constant return exits 660. Every original
// receiver, early distance, request transfer, expression tree and body restored.
// Round 399: Native slot callback input, original/actor-first lookup, with entry/late result defaults,
// constant-return exits and early rejection: 375/413/409/426/425/393/440/413. Body and declaration
// restored.
// Round 38: Common result set by independent final failure tests, all six field orders 375
// each fast; nested success assignment 380; failure-result ladder 373, all 1549 bytes.
// Two-point best rejected; original result expression, defaults and complete body restored.
// Round 428: native short/word/long/dword completion result 404/404/406/406;
// those result widths with actor-first acquisition 401/401/403/403. All 1549 bytes;
// result spill and actor/settings/prop allocation remain; original bool result and lookup order restored.
// Round 238: complementary rejection result bool/byte/short/long 394/394/403/401;
// those domains with actor-first acquisition 419/419/406/404. Original positive
// bool result, lookup order, early distance and complete body restored.
// Round 37 (lane 1, fast): no facing pointer, the facing read through the prop view 401; the settings
// threshold field in a named local 406; the actor before the settings call 413; that with
// `if (!settings || f13 || f14 || f2d) return false;` and a direct final return 393 (1549 bytes, frame
// 0x40 and all four pushes at entry as retail; ours keeps arg_0/actor/settings/slot in EBX/EDI/ESI/EBP,
// retail in EDI/EBP/memory/ESI with the prop in EBX); the slot pointer declared first there 393.
// Round 249: Repeated actor/request truth snapshots, singly/both 400/401/394;
// actor-first counterparts 402/425/415; both with late false default, original/actor-first
// acquisition 426/429. All three predicate calls, early distance and complete original body restored.
// Round 471: Complete persistent actor/settings/slot/prop lexical priorities in eight
// role-correct identity sets 375 each. Original pointer names, observations and body restored.
// Round 145: ignoring register names, ours differs from retail in about 100 instructions (entry order,
// result byte, prop home, facing reads, constant exits). Actor first with `if (...) {...; if (!f14 && !f13
// && !f2d) return true;} return false;` 413 (1523 bytes); actor first with the result byte 413 (1555);
// constant exits alone 440 (1517); actor first with `return !f14 && !f13 && !f2d;` in the arm 393 (1549:
// settings spilled at [esp+0x10] as retail, but arg_0 kept in EBX and the actor in EDI); that with the
// first facing dot read off the prop view 408 (1556).
// Round 55 (lane 10, fast): on the actor-first form with constant returns (393 re-measured): the slot pointer
// declared first 393; the settings rejection as its own early return 410; the prop pointer declared with the
// lookups at function scope 395; the prop pointer cleared in the prop-less else arm in place of its NULL
// initializer 385 (the settings pointer then lives only at [esp+0xc] as retail's [esp+0x10], but arg_0 stays in
// EBX and the prop goes to ESI; retail's `xor ebx, ebx` before the NONE test shows the NULL initializer is
// retail's); the prop index in a named local 393.
// Round 289: Complete facing value with actor-first/target position/target velocity values, masks
// 0..7, 473/467/514/520/505/524/522/556. All restored; original facing receiver,
// observations, lookup order, early distance and complete body retained.
// Round 456: Facing fallback/secondary direction/planar-test memmove transfers, subsets 1..7
// 378/381/410/381/386/387/420; all plus three request planar transfers 414.
// Original copies, early distance, lookup order, arithmetic trees and full body restored; persistent actor/settings/prop homes remain.
// Round 72 (lane 16, fast; aligned register-blind distance in brackets, control [109]): actor first 413 [136]; a late
// `&field_2d` pointer with constant exits 413 [109], with a result 413 [136], one expression exit 393 [116]; the facing
// pointer declared inside the second test 416, on the original order 378; a named velocity pointer 398 [112]; both 398
// [106] with retail's `xor ebx, ebx` prop and frame 0x44; dot3f in the three facing tests 407/398/398, all 407; early
// rejection 398; slot typed parameter 398 (same code); struct copy of the 2D facing 406. Ours keeps arg_0/actor/slot in
// ESI/EDI/EBP, retail in EDI/EBP/ESI, and that rotation dominates the positional score. Restored.
// Round 304: primary/secondary displacement production in all six uniform coordinate orders,
// then primary-only/secondary-only kji: 375 each. Original stores and complete body restored.
// Round 479: Shared add-scaled then point-difference prediction pipelines, original/native-point/in-place
// primary and secondary pairs: 376/375/375/377/376/375/376/377. Original producers and include set restored;
// early actor/settings/prop carriers and prediction homes remain.
// AC489: Absent-prop, unsubmitted-request and inactive final-processing phase ownership,
// seven subsets 388/397/375/410/388/397/410; complete graph with separate secondary admission
// guards 410. Original body restored; frame agrees and early actor/settings/prop carriers remain.
// m3 lane 11 r63 (fast), on the actor-first form with `return !f14 && !f13 && !f2d;` in the arm (393
// re-measured; retail passes arg_0 to the settings call in EBX from EDI, keeps the actor in EBP and spills
// the settings pointer, ours spills the actor): settings test nested apart from the flag tests 393; prop-less
// arm first 401; slot pointer before the settings call 393; prop lookup before the clock 393; a four-use
// `&field_2d` pointer in the tail 393. All restored to the 375 body.
// Round 139 (m3 lane 5, fast): actor first with constant exits 393; with a two-use settings distance local at the
// final calls 403 (1554 bytes); with the default threshold before the clock 393; that threshold order alone 375 (same
// code); the two-use distance local alone 425 (1567 bytes).
// Round 47 (lane 15, fast): actor first with `return` of the expression 393, constant returns 413 (1523 bytes); settings rejected
// early 410; all rejections early 393; prop declared at entry 395; slot read inside the settings arm 393. Retail keeps arg_0 in EDI,
// actor EBP, slot ESI, prop EBX with settings only at +0x10; every actor-first form keeps arg_0 in EBX.
// AC505: Branch-owned near/predicted request-kind and active-state stores, masks
// 1/2/4/3/5/6/7, 378/374/375/375/378/374/375; all with bounded request admission 375.
// NOT kept: best gain 1; original stores and complete body restored. Early carriers remain.
// Round 139 (m3 lane 5, fast): actor first with constant exits 393; with a two-use settings distance local at the
// final calls 403 (1554 bytes); with the default threshold before the clock 393; that threshold order alone 375 (same
// code); the two-use distance local alone 425 (1567 bytes).
// AC507: Active/inactive unit-admission call results in bool/byte/short/long storage,
// 375/375/375/375 and 375/375/375/375. NOT kept: one-use results do not match;
// original calls, observations and complete body restored. Early carriers remain.
// AC509: Admission rejection to the sole result return, compound/negative-result/positive-result/
// settings-owned gates: 374/407/407/374; actor-first versions 413/435/435/413. NOT kept:
// best gain 1; original acquisition, result, admission and complete body restored. Early carriers remain.
// AC511: Actual header-free slot-member record with entry/branch false result,
// direct completion and early admission, original/actor-first acquisition:
// 387/440/425/440/410/413/393/413. NOT kept: native receiver/return lifetime graphs
// regress; original record, lookups, result and complete body restored.
// AC513: Existing native actor-pool getter at original/readonly/actor-first producers
// 375/375/413; actor-first direct completion 393; metadata-owned admission and
// single failure-result join 374/374; direct request direction 375; every-use facing
// 401. NOT kept: best gain 1 and no exact match; original getter, include set and body restored.
// AC516: Actual request-submission call result, bool/byte/short/long at its producer
// or with the request-owned uninitialized declaration: 375/375/375/375/375/375/375/375.
// NOT kept: one-use call-result storage unmatched; original call, state stores and complete body restored.
// AC519: Planar normalization-return residence, facing/request/fallback subsets
// 1..7 and one shared planar-length carrier: 375 each. NOT kept: no byte match;
// original normalization calls, early distance, result and complete body restored.
// AC523: Partial-metadata returned result, bool/byte/short/long with
// original/actor-first acquisition pairs: 440/413/429/403/401/412/403/414.
// NOT kept: results regress and shorten away from retail; original admission,
// lookups, early distance, result, request and complete body restored.
// AC527: Complete distance-or-deadline stop result, positive/complementary bool/byte/short/long,
// 383/383/383/383/383/383/383/383. NOT kept: result residence unmatched; original short circuit,
// state-publication arms, clock/rounding observations and complete body restored; early carriers remain.
// M384: Complete prediction/heading ready/blocked request results, bool/byte/short/long:
// 375/375/375/375/375/375/375/375. NOT kept: no byte equality for the flag lifetime;
// original request admission and full body restored; early actor/settings/prop homes remain.
// m3 lane 1 r71 (--fast; masked = aligned count with registers and esp offsets masked, base 163): LEAD, not kept because the score rises: the actor looked up first with
// constant returns 413/1523 (masked 86); plus the velocity field as a named pointer used eight times 398/1549 (75); plus the direction pointer declared inside its test
// 398 (65); plus the second distance's zero assigned in its arm 406 (65); plus the planar pair copied whole 414 (59). Settings then sit in memory and the prop in EBX as
// retail; what is left: arg_0 ESI (retail EDI), actor EDI spilled (retail EBP, the extra slot makes frame 0x44 against 0x40), slot EBP (retail ESI), the first dot's term
// order, `comiss` against the memory zero after the normalize, and the request's word/dword store order. On that base the slot as the parameter itself 422/1532 (60), the
// prop at function scope 397/1560 (73). Same code, no change: slot declared first or middle, all six dot term orders, dot operands swapped, renamed locals (three sets).
// One-link harness not faithful here (control 442 at 1580 bytes).
// AC560: Proven metadata/returned state/view record references, seven subsets, then facing
// reference: 375/375/375/375/375/375/375/375. NOT kept: no byte equality; early actor/settings/prop homes remain.
// Original receivers, early distance, result, observations and full body restored.
// Round 90 (m3 lane 16, fast, on the 375 form): the prop pointer uninitialised and cleared in the prop-less arm 399
// (1558 bytes); the slot pointer declared first 375 (same code); the prop lookup before the clock 380; a velocity
// pointer for the magnitude call and the eight prediction reads 397 (1576 bytes); the request direction stored
// through its pointer 375 (same code). Aligned by sequence, 263 rows differ.
// Round 179 (m3 lane 4, fast, the file's 15 matched functions and 0x265d30 matched each time): actor first with
// `return !f14 && !f13 && !f2d;` in the arm re-measured 393 (arg_0 EBX, actor EDI, settings ESI, slot EBP, prop in
// arg_1's home); on the 375 body: the distance left uninitialised and zeroed in the copy arm 384 (1551 bytes); a
// separate local for the second prediction time 375 (same code); the prop index in a two-use local 375 (same code);
// the facing pointer taken straight from the 0x25d740 call, no view local, 375; the settings test as its own `if`
// around the flag tests 374 (one count, not kept); the facing-test planar pair copied whole 384. Retail's two
// `local_9 = *local_8` copies stay separate (the copy arm jumps past a local_6 reload); ours cross-jumps them.
// Round 106 (lane 9, fast; re-measures of lane 1 r71's chain on the current base): actor first with constant returns
// 393 (1549 bytes, masked 134), plus the velocity field through a named pointer 417 (1563), plus the direction
// pointer inside its test 412 (1560), plus the second distance's zero in its arm 420 (1560), plus the planar pair
// copied whole 412 (1552). Retail's homes: arg_0 EDI, actor EBP, slot ESI, prop EBX, settings in memory.
// Diagnostic: 0x110ab0 as an opaque stub leaves 375 (masked 134), so that unmatched callee is not the cause.
// Lane 12 r107 (fast; masked aligned count with registers and esp offsets masked in brackets, 124 at 375): lane 1 r71's lead
// rebuilt (actor first, constant exits, a velocity pointer for every field_1c read, the direction pointer declared inside the
// 0x110ab0 test, the second distance's zero in its arm, the planar pair copied whole) 422 [90] (1532 B, frame 0x44: ours arg_0
// ESI, actor EDI spilled around 0xe6900's EDI argument, slot EBP; retail arg_0 EDI, actor EBP, slot ESI). On it: a separate
// local for the second prediction time 422 (same code); the first prediction in i, j, k order 418 [91] (1535 B); without the
// velocity pointer 420 [111] (1525 B); `return !f14 && !f13 && !f2d;` in the arm 411 [99] (1549 B); that with the distance zero
// at its declaration 403 [102] (1549 B), and with the planar pair as `{i, j}` 407 [106] (1555 B).
// Round 169 (m3 lane 6, fast with the file's 15 matched functions and 0x1aab50): a forceinline facing-request helper shared
// with 0x1aab50 (memset, mode, type, planar direction, both normalize2d fallbacks, 0x0e6900 and the entry request) 375 (same
// code); a forceinline predicted-offset helper (target velocity times scale plus its point minus the origin, i, j, k: retail
// gives i, j, k xmm1/xmm2/xmm3 in both functions) for both predictions here and 0x1aab50's 375 (same code; 0x1aab50 444);
// a forceinline planar facing test shared with 0x1aab50 (cosine as a parameter) 384; the final result set by
// `if (...) result = true;` 380; the first facing dot read through the prop view (retail's `[edi + 0x34]`, then `add edi,
// 0x2c`) with the facing pointer kept for the rest 394 (1555 bytes).
// M3 lane 1 r90 (fast with the file's functions and 0x265d30; aligned/register-masked counts in brackets, control 375
// [263/104]): base B = the actor looked up first, `if (!local_1 || f13 || f14 || f2d) return false;` and `return !f14 &&
// !f13 && !f2d;` in the arm, re-measured 393 [266/104]; B with the -0.4 facing dot read off the view (round 145's form,
// re-measured 408 [179/99], 1556 B) = B2. New on B2: a pointer for the prop velocity's eight reads 451 [322/83] (frame
// 0x44, 1588 B); the planar pair copied whole 402 [281/89] (1536 B); the second distance left uninitialised and zeroed in
// its copy arm 395 [175/97] (1558 B, line count equal to retail's) = B3; on B3 the planar pair copied whole 399 [288/98]
// (1549 B), and a late pointer to field_2d for the tail 395 (same code). Retail keeps the prop in EBX, then the velocity
// pointer (`add ebx, 0x1c`) for magnitude3d, and the weight in memory across that call (our link keeps it in XMM4: the
// same magnitude3d register-summary lead as 0x1d24a0's). All restored.
// M3 lane 14 r80 (fast; masked = aligned count with registers masked, 106 at 375): retail keeps the view pointer in EDI across the
// second 0x110ab0 call and turns it into the facing pointer in place (`add edi, 0x2c`) in the middle of the first dot, reading
// facing.k/j off the view (+0x34/+0x30); ours forms the facing pointer in ESI straight after the view call, and so does every
// facing form tried. Retail likewise turns local_6 into its field_1c pointer in place (`add R, 0x1c`) for the magnitude call.
// New: the facing read through the view at each use plus a velocity pointer for the magnitude and all nine field_1c reads 450
// (1601 bytes, masked 163); that with the actor first 457 (1593, 264); the facing through the view with the actor first 389 (1556,
// 129); that with the result returned in the arm (`return !f14 && !f13 && !f2d;`, `return false;` last) 386 (1549, 154); the facing
// through the view with that return on the original order 408 (1549, 153). Re-measured: actor first 413 (1555, masked 134); the
// velocity pointer alone 397 (1576, masked 136).
// M3 lane 2 r73 (plain with the file's 17 functions and 0x265d30; aligned 263, masked 102 at 375): the 0.866 planar test
// through vector2f_products.h's dot_product2d 375 (masked 103: the -0.4 dot's j product takes the actor field first).
// Census of the other natural forms, all listed above with scores: dot3f at the three facing dots 407/398/398 (all 407),
// the one-use clock read at its use 391, the facing pointer straight from the 0x25d740 call 375, the actor first 413,
// constant exits 440, the prediction pipelines through the point helpers 375-377, a separate second prediction time 375,
// the slot pointer declared first 375, the prop lookup before the clock 380.
// M3 lane 1 r99 (fast with the file's 17 functions and 0x265d30, all MATCH throughout; base 375). Reading of the listing: retail
// gives EBX to the prop, so arg_0 takes EDI and is copied to EBX for 0x1e4f90, and the settings pointer is the one left in memory;
// ours loads arg_0 straight into EBX (the register 0x1e4f90 takes it in), keeps the settings in ESI and leaves the prop in arg_1's
// home, so the question is why the prop outranks the settings in retail (both have six reads). The prop pointer declared first at
// function scope and cleared where it was 375 (same code); that with the actor looked up first 413 (same code as actor first
// alone, re-measured 413); retail's entry read literally (actor, settings tested at once with `return false`, then the slot and
// its three flags, the result returned as the expression) 410 (1549 bytes); that with the prop declared first 410, with the prop
// declared and cleared at the very top 409; the slot and the actor ahead of the settings call 413; the settings distance read
// once into a local for its three later reads 406 (1533 bytes), with retail's entry 421 (1529 bytes). Declaration order and
// position do not decide the tie. Body unchanged at 375.
// Round 103 (m3 lane 10, fast with 0x1aab50 382): the rejection as an early `return false` and the end as `return !f14 && !f13 &&
// !f2d;` on the settings-first order (no result byte) 425 (1532 bytes); the request's type-0x1a direction as a typed point2f
// member at +8 of the request arguments (shared header; here and in 0x1aab50) 375/382 (same code, not kept); the velocity weight as
// one conditional expression 388 (1556 bytes); the zero length local declared just before the facing test 379; the second
// prediction vector declared at the top of the prediction arm 375 (same code). Register-masked, 249 lines still differ, all
// homes: retail puts the weight and then the zero length in arg_1's home and keeps the zero length in the comparison's XMM0.
// T105: Progressive final-result logical/bitwise refinement, bool/byte/short/long:
// 375/395/404/406/375/373/406/407. NOT kept: two-point best is below the gate
// and no native result/carrier equality; original result and complete body restored.
// M3 lane 11 r100 (fast with the file's functions and 0x265d30, 16 MATCH in each; 0x1aab50 at its own 382): the actor
// looked up before the settings call with constant exits (`if (!local_1 || f13 || f14 || f2d) return false;`, the
// final expression returned) re-measured 393 (frame 0x40): ours then gives arg_0 EBX (0x1e4f90's register), the actor
// EDI (spilled at [esp + 0x20]), settings ESI (split: ESI later serves the facing pointer) and arg_1 EBP, prop in
// arg_1's home; retail arg_0 EDI, actor EBP, arg_1 ESI, prop EBX, settings at [esp + 0x10] only. On it: the arg_1 view
// declared first 393 (same code); the settings test as its own early return 410. Diagnostics (reverted, not source
// forms): one settings read fewer (the -0.4 test's distance replaced) 403 and one prop read more 407, settings still
// ESI in both, so reference counts alone do not rank prop over settings here. Body unchanged.
// m3 lane 12 r125 (fast with 0x1aab50 and 0x265d30, control 375): the view and state pointers through the existing
// prop_node_view / prop_node_state 375 (same code). The actor looked up before 0x1e4f90 crossed with constant exits,
// local_2 declared first and the prop pointer at function scope: 413 (1555 bytes), 408 (1550), 413, 408, 393, 398, 393,
// 398 (the constant-exit four at 1549 bytes); every actor-first form keeps arg_0 in EBX and the prop in memory.
// m3 lane 15 r85 (fast with the file's functions and 0x265d30, 16 MATCH each time, 0x1aab50 at its own 382; control 375,
// register-masked 106). Re-measured lane 11 r100's actor-first, constant-exit form 393 (masked 113: arg_0, actor, settings,
// arg_1 and prop sit in EBX/EDI/ESI/EBP/arg_1's home where retail has EDI/EBP/[esp + 0x10]/ESI/EBX). New: the prop arm
// tested as `else if (local_0->prop_index != NONE)` in place of `else if (local_3)` 370 (1549 B, but masked 118: a
// positional drop only, five points, not kept); that on the 393 form 393; that with the prop's NULL default dropped 392
// (1550 B), on the 393 form 391; the actor looked up inside the block after the slot tests 408 (1558 B), with the prop-index
// test 427 (1570 B). The tail's `lea R, [slot + 0x2d]` field pointer is the same code in both builds (ESI here, EBP in retail).
// M3 lane 13 r95 (fast with the file's functions and 0x265d30, all matched but 0x1aab50 at its own 382; control 375):
// `s_unit_request local_17 = {0};` for the memset 374 (positional only: it drops the zero store to the type field that
// retail keeps before its 0x1a store; one point, not kept); in the 0.8 arm the field_15 store ahead of the copy 387; in
// the first arm the field_15 store after the two negated components 379; the request's unknown6 store ahead of the
// direction copy 375, field_12 set ahead of the submit call 375, the second prediction's field_15 store after its copy
// 375 (other code each). Same code (not counted): the view fetched ahead of the state. Body unchanged.
// M3 lane 7 r165 (fast with the file's functions and 0x265d30, 16 MATCH each time, 0x1aab50 at its own 382; control 375,
// aligned 263): the first arm's negated facing as `-local_8->i` / `-local_8->j` 390; the planar copy for the 0.866 test as
// `*(point2f *)&local_9` 384; the facing pointer declared inside the `!function_110ab0` block 378; the actor's facing through
// a named pointer for its six reads 375 (aligned 265); the actor's position through a named pointer for its six reads 377.
// Body unchanged.
// P539: Isolated first facing-test outcome, positive/complementary bool/byte/short/long:
// 377/377/377/377/377/377/377/377. NOT kept: no native entry/carrier repair or byte equality; original direct
// comparison, early distance, all predicate calls and complete body restored.
// M3 lane 1 r109 (fast with the file's functions and 0x265d30, 16 MATCH each time, 0x1aab50 at its own 382; control 375):
// `bool result = false;` declared after the three lookups 409 (1519 B, frame 0x3c: the result goes to AL); diagnostic,
// restored: `inline` on magnitude3d's definition (src/unknown_023540.cpp) with the actor first and constant exits 391 (1555 B,
// frame 0x44, the actor spilled; lane 11's 393 form without the inline); the zero length left uninitialised and zeroed in
// the copy arm (on the main order) 384 (1551 B); the first prediction written i, j, k 375 (same code); the request declared
// at the top of the facing block 375 (same code). Retail keeps the weight in memory and rebuilds 0.0 after the magnitude3d
// call, where ours holds the zero in XMM5 across it (the 0x24590 register-summary lead again).
// MiniMax I (11-15): no new form, no lower score (375): the actor looked up before the settings call, with the entry
// declarations in that order, measures 413 (1555 bytes) again - the actor pointer then takes edi and is spilled at
// [esp + 0x20] and the frame grows to 0x44, where retail holds the actor in ebp, the slot in esi and the prop pointer
// in ebx, and keeps the settings only in its home. The frame, the length and the carriers are the whole difference.
// P575: Near-distance/prediction admission, positive/complementary bool/byte/short/long:
// 377/377/377/377/377/377/377/377. NOT kept: no exact actor/prop/prediction-home repair;
// original comparisons, receivers, lookups, vector operations and complete body restored.
// m3 lane 1 r115 (fast with 0x1aab50 and 0x265d30, control 375, register-masked 103): the 0.8 arm's `field_16 ? 2 : 0` as
// if/else 378 (1553 B, masked 112); the field_34 arm's one as if/else 374 (1549 B, masked 110: positional, not kept); both
// 375 (1552 B, masked 112). The tail around 0x1f4280 / 0x1a9d80 / 0x1a9e00 differs only in registers (retail's field_2d
// pointer in EBP); the actor-first, constant-exit, velocity-pointer and prop forms and their combinations are listed above.
// AC564: Explicit false result from split admission, settings-first 440/440/440/427
// and actor-first 413/413/413/400 (last in each group gives each test its own arm).
// NOT kept: all shorten and regress. Early actor, settings, slot and prop homes still differ.
// MiniMax I (11-17): no new form, no lower score (375): retail computes the actor pointer before the call to
// 0x1e4f90 and keeps it in ebp, this build computes it after the call and keeps it in ebx; the actor-first
// declaration order measures 413 again (the actor pointer then takes edi, is spilled at esp+0x20 and the frame grows
// to 0x44), the slot between the two lookups measures 413 as well, and the same order with the result declared last
// measures 426.
// M3 lane 16 r133 (fast with the file's matched neighbours, 0x265d30 and the callees; control 375): the slot parameter
// typed as the slot view with no local copy 375 (the same code but for one read's register); re-measured actor first with
// `if (!settings || f13 || f14 || f2d) return false;` and the direct final return 393 (listed; arg_0 EBX, actor EDI
// spilled, settings ESI, slot EBP, prop in the slot argument's home, where retail has EDI/EBP/memory/ESI and the prop in
// EBX); on it the slot parameter typed as the view 393 (same code); the final result set by `if (...) result = true;`
// 380; the actor declared first and assigned after the settings call 375 (same code); the prop lookup first in its block
// (ahead of the clock and the threshold) 380.
// Round 193 (m3 lane 6, fast with the file's functions and 0x265d30, 16 MATCH each time, 0x1aab50 at its own 382; control
// 375, aligned 263, register-masked 102). Reading: retail gives up arg_0's EDI inside the facing block (EDI holds the
// view, then the facing pointer, then 0xe6900's argument) and reloads it from the parameter's home at 0x1aa666 on those
// paths only; the prop takes EBX between the calls that take arg_0 there, and the settings never hold a register. Ours
// colours the long-lived values in the order they are first set (arg_0, settings, actor, slot on the 375 body; arg_0,
// actor, settings, slot with the actor first), so the prop, set last, is the one left in memory. Re-measured: actor first
// with `if (!settings || f13 || f14 || f2d) return false;` and the final expression returned 393 (aligned 266, masked
// 104). New, on the 375 body / on that 393 form: arg_0 read once through its own address at the tail for the three
// tail calls 375/393 (same code: the read is forwarded); read through its address at each of the three 375/393; a
// volatile read of it at each of the three 417 (1562 bytes)/392 (aligned 330, masked 117: arg_0 keeps EBX at entry).
// Diagnostics, restored: the settings pointer volatile 419 (1561 bytes), on the 393 form 402 (arg_0 EBX, actor EDI
// and spilled, slot EBP, prop ESI with a copy in arg_1's home); on the 393 form a volatile read of arg_0 at the three
// calls that take it in EBX (0x1e4f90, 0x1a9d80, 0x1a9e00) 392 (all four pushes at entry and the prop in EBX as retail,
// but the actor EDI and spilled, settings ESI, slot EBP; masked 114); both of those together 404 (1562 bytes: arg_0
// ESI). Neither the settings' register nor arg_0's EBX preference alone is what separates the two colourings.
// Lane 13 r112 (fast, control 375, aligned 263, registers masked 124): re-measured the actor-first form with `if (!settings
// || f13 || f14 || f2d) return false;` and the final expression returned 393 (aligned 266, masked 126). On it: the final
// result as `!(f14 || f13 || f2d)` 393 (same code); the entry test as `!(settings && !f13 && !f14 && !f2d)` 393 (same code);
// the end as `if (f14 || f13 || f2d) return false; return true;` 413 (1523 B, masked 108); the slot pointer declared between
// the actor and the settings call 393 (same code). On the kept body: the result as `!(f14 || f13 || f2d)` 375 (same code);
// the entry test as an early `return result;` 440 (1517 B, frame 0x3c). Diagnostics, restored: three, eight and sixteen
// extra byte reads through the prop pointer in the facing arm on the actor-first form 436/481/546: the prop then takes ESI
// (with a copy kept in arg_1's home), arg_0 moves to EBP and the actor stays in EDI, never retail's slot ESI / arg_0 EDI /
// prop EBX / actor EBP. Read from the listing again: retail evicts arg_0 from EDI for the view pointer in the facing block
// and reloads it from its parameter home at the tail, where ours evicts the settings from ESI for the facing pointer.
// MiniMax G (11-18): no new form, no lower score (375): computing the actor block before the settings call, as
// retail does (four pushes at entry and the block in EBP), gives 413 here because this build then spills the actor
// pointer instead of keeping it in EBP; retail's own order is (type, query, block), with the block in EAX and the
// query in EDX, and this lane may not change the parameter order.
// M3 lane 16 r140 (fast; control 375, register-masked aligned 102): the result declared after the three lookups, actor
// first, 426 (1525 B: the result then sits in AL through the entry tests); in the original order 409 (1519 B); the
// planar test pair as an aggregate copy (`point2f local_16 = *(point2f *)&local_9;`) alone 384 (the copy becomes retail's
// integer moves but the request's word store and the facing products move); a `vector3f const *` to the object's
// velocity (field_1c) for the length, the dot and both prediction rows 397 (1576 B, frame 0x44, masked 90: the
// prediction block then reads the velocity through EBX as retail); that with actor first and the listed early `return
// false` / returned final expression 417 (1563 B, masked 82: the settings pointer then lives only in its frame home as in
// retail; arg_0 ESI, the actor EDI with a spill at +0x24, the slot EBP); plus `local_13` declared at the dot test
// instead of the block's top 423 (masked 79: retail's fresh `xorps xmm0` zero at that compare). Left: the actor spill
// and frame 0x44 (retail keeps it in EBP), the facing pointer formed late (fold-then-form) and the shared copy tails.
// Typed actor row after/before settings 375/413; early row base with/without early slot 408/408;
// early absolute actor slot 375. Settings declared in the admission test, then actor first and
// typed actor first 409/413/413. NOT kept: ties or regressions, actor/settings/prop homes remain.
// M3 lane 1 r126 (fast with 0x1aab50, 0x265d30, 0x1a9d80, 0x1a9e00, 0x25d740, 0x25d690; control 375, aligned 197): the facing
// pointer as a two-definition local (NULL, then the view's address) in its block 375 (same code), declared NULL beside the
// prop 374 [200] (the NULL is dropped: the pointer is still formed straight after the view call, not retail's late `add edi,
// 0x2c`); re-measured actor first 413 (1555 B) and actor first with the early `return false` and the returned final
// expression 393 [208] (arg_0 EBX, actor EDI spilled, settings ESI, slot EBP, prop in arg_1's home against retail's EDI,
// EBP, memory, ESI, EBX); on that the two-definition facing pointer 393 (same code); the prop pointer left uninitialised and
// set to NULL in the no-prop arm 399 (1558 B).
// M3 lane 11 r122 (fast with the file, 0x265d30 and the callees; register-masked aligned count 102 at 375): on the
// actor-first form with `return !f14 && !f13 && !f2d;` in the arm (393 re-measured, masked 104): the clock and the
// default distance declared at the top 393 (same code), on the 375 body 375 (same code); the clock read at the top of
// the settings arm 393; the prop lookup ahead of the clock 393 (same code); the field_12 arm moved after a prop arm
// tested `!field_12 && prop` 414 (1531 B). Reading: retail gives EBX to the prop ahead of arg_0, which every form here
// passes to its EBX-argument callees from EBX.
// Facing k+j before forming the direction pointer 400; separate k and j products 402;
// actor first on those forms 419/427; actor first with the partial dot and direct completion 393;
// partial dot with prediction velocity pointer 427, actor first on it 467; actor first with the
// partial dot and one mode read 419. NOT kept: entry or view scheduling still differs and scores rise.
// M3 lane 5 r210 (fast with the file's neighbours; control 375, register-masked 67): actor first 413; actor first with
// `return !f14 && !f13 && !f2d;` in the arm and `return false;` last (B) 393; B with a `vector3f const *velocity` for the
// magnitude call and every field_1c read 417 (1563 B); that with the planar pair copied whole 408 (1555 B); the velocity
// pointer and the whole planar copy on the body 393 (1568 B); B with the velocity pointer and the first facing dot's k
// and j read off the view 455 (1593 B); B with that facing read and the whole planar copy 411 (1531 B). Retail stores the
// zero weight to arg_1's home before the 0x24590 call and reloads it after (0x1aa318, 0x1aa379), so it treats 0x24590 as
// clobbering XMM where our link keeps the weight in XMM4: BLOCKED-BY 0x24590 (its register summary; `inline` on it
// raised six callers in earlier rounds).
// planar output aggregate near and aggregate prediction transfers 406; planar output component near and aggregate prediction transfers 387; planar output aggregate near and component prediction transfers 376; planar output component near and component prediction transfers 371; planar output aggregate near and aggregate prediction transfers with actor first 415; planar output component near and aggregate prediction transfers with actor first 414; planar output aggregate near and component prediction transfers with actor first 423; planar output component near and component prediction transfers with actor first 373.
// NOT kept: The best planar form scores 371 at retail length, a four-point gain. The actor-first component form scores 373 and moves the first difference to +0x9. Neither meets the retention threshold. The original actor, settings, and request lifetimes are restored.
// Actor/slot names, settings/prop names and two orders of all four names:
// settings-first 375/375/375/375, actor-first 413/413/413/413.
// Typed settings view after admission, with existing or later slot binding:
// settings-first 375/374, actor-first 413/413.
// NOT kept: the one-point gain leaves the late actor read. Actor-first forms
// reserve 0x44 instead of 0x40, spill the actor and grow to 1555 bytes.
// Unit handle in facing arm or at slot/facing boundary 389/385; live unit field
// at the same boundaries 374/375. With actor lookup first 408/418/409/413.
// NOT kept: the one-point gain leaves entry scheduling unresolved, and the
// actor-first forms enlarge the 0x40 frame.
// Round 125 header: 389 (was 407; 259 in a full build with stand-in SDK headers before magnitude3d was defined `inline`, 375
// Earlier 389 (was 407; 259 in a full build with stand-in SDK headers before magnitude3d was defined `inline`, 375
// earlier): the actor's table entry is formed before the
// 0x1e4f90 call, there is no result local (the block returns true and the function ends with return false, retail's
// two epilogues at 0x1aa6c5 and 0x1aa6d1), a pointer to field_1c is taken at the top of the third arm, local_8 is
// declared inside the 0x110ab0 block with the first dot written through local_7, and the planar copy is one
// point2f assignment (retail's two integer moves at 0x1aa54f).
// M3 lane 2 r125 (H2M_FAST, kept form confirmed with check.py --fast and plain with the file's 17 matched functions and
// 0x265d30; base 407 at 1575 B, frame 0x44). Since 0x24590 is defined `inline`, the normalize result's `= 0.0f` declared
// at the arm's top is live across that call and takes a frame slot; retail keeps it in the zero register of the later
// dot test. KEPT 407 -> 389 (1563 B, frame 0x40): the result declared bare and set to zero in the branch that copies
// the facing vector. Left: the prop pointer goes to arg_1's home where retail keeps it in EBX (the prop-view pointer
// takes EBX and the facing pointer EDI, where retail turns one into the other in EDI with `add edi, 0x2c`), and the
// third arm's products take the scale as the copied operand where retail loads each direction component first.
// Tried: that declaration moved to the dot test instead 393 (a move, not kept); with it the facing dot read through
// the facing pointer 374 (1549 B, but the callee-saved registers rotate: aligned 251), its k and j terms only 374;
// on the kept form: the facing dot through the facing pointer 410 (1549 B), only its i term 392 (diagnostic), the
// facing dot named ahead of the facing pointer 401; one to three redundant parenthesis pairs around the facing dot's
// first or last product, the first row's product or the weight dot's first product 387-392; the rows written
// `scale * component` and the weight dot written component-first 389/389 (the same code).
// M3 lane 1 r147 (fast; control 389, register-masked aligned 49): the first facing dot through the facing pointer (all
// three terms) 410 (1549 B: the prop takes EBX and the view becomes the facing pointer in place, `add esi, 0x2c`, but
// the slot, view and actor rotate to EBP/ESI/EDI with the actor spilled, frame 0x44; the sum comes out k, i, j); its
// products written actor-first 410, its terms written i, j, k 410 (same code); the dot as `dot3f(facing, &actor->...)`
// 412 and the other way round 412 (1549 B, sums j, k, i); only its i term through the facing pointer 392 (1568 B, the
// load folds back onto the view's base); no facing pointer, every use read as `local_7->unknown2c` 392 (1564 B).
// LEAD (not kept, a gain of 5): the facing pointer taken straight from the 0x25d740 call (no view local) with the dot
// through it 384 (1551 B, masked 39 against main's 49; the pointer is formed before the 0x110ab0 call where retail
// forms it after it from the view kept in EDI, and the same rotation as above); on it the slot declared first 384 and
// the settings test as its own `if` around the flag tests 384 (same code).
// LEAD (match-only, not kept: a one-use named part): the first facing dot named through the existing dot3f
// (`real local_21 = dot3f(&local_7->unknown2c, &local_0->unknown290);`) ahead of the facing pointer, tested as
// `-0.4f > local_21` 377 (1549 B, plain-confirmed with the file's functions, which stay as they were): the dot is then
// retail's to the instruction (view first, k and j off the view, `add esi, 0x2c` in place, i through the facing pointer)
// and the prop takes EBX, but arg_0/view/facing take ESI, the actor EDI (spilled, frame 0x44) and the slot EBP where
// retail has EDI, EBP and ESI; with the weight dot also through dot3f 377 (register-masked aligned 30 against main's
// 49; left the rotation, the actor spill, one copy tail and the second prediction's store order). Without the name:
// the same dot3f call in the condition 414; no facing pointer with that call 386 (1558 B, a gain of 3); that with the
// weight dot through dot3f 413 (1578 B), and the sign dot too 435 (1575 B); main's body with only the weight dot
// through dot3f 389 (same code); on the 377 form the slot declared first 377 and the sign dot through dot3f 377 (same code).
// Absent-prop arm first 390, inactive-slot nesting 399, both 404.
// Direct slot argument 395, with absent-prop arm first 396; entry slot reference 389.
// Checked prop binding 402, with absent-prop arm first 403.
// NOT kept: the prop spill persists. The closest length is 1558 bytes at 390.
// M3 lane 3 r291 (H2M_FAST with 0x265d30 and 0x1aab50; control 389 at 1563 B). Reading: ours holds the view in EBX and
// forms the facing pointer in EDI with a separate `lea`, so the prop loses EBX and lives in arg_1's home; retail keeps
// the view in EDI, reads the k and j terms off it, turns it into the facing pointer in place (`add edi, 0x2c`) and reads
// the i term through that, which leaves EBX to the prop. Tried on the -0.4 facing dot: k and j through the view, i
// through the facing pointer 392 (1568 B); every product written actor-first 389 (same code); actor-first through the
// facing pointer 410 (1549 B: retail's `xor ebx, ebx` prop and length, but arg_0 ESI, the actor EDI and spilled, the
// slot EBP, frame 0x44); that with the prop pointer declared at the function's top 410 (same code); the dot written
// `dot < -0.4f` 389 (same code).
// M3 lane 16 r172 (H2M_FAST with 0x265d30, MATCH; control 389): re-measured the facing dot through the facing pointer 410
// (1549 B; prop EBX and the in-place add, but arg_0 ESI, actor EDI spilled, slot EBP, frame 0x44) and r147's lead with the
// facing pointer straight from the 0x25d740 call 384 (1551 B). On the 384 lead: the dot as `dot3f(local_8, &actor)` 404
// (1549 B), as `dot3f(&actor, local_8)` 404, written i, j, k 384 (same code). On the 410 form: the three facing copies
// read through the view 410, the weight dot through dot3f 410 (same code each). Body unchanged.
// M3 lane 15 r137 (H2M_FAST; control 389 at 1563 B, aligned exact/stack-masked/register-masked 190/92/30; main has
// retail's homes for arg_0, actor and slot and loses only the prop to the view, which takes EBX apart from the facing
// pointer): the -0.4 facing dot through the facing pointer with its three terms in each of the six orders, and with
// the products written actor-first in two orders, 410 each (1549 B, same code: the sum is emitted k, i, j whatever the
// order; aligned 278/159/39); the facing pointer declared right after the 0x25d740 call (ahead of the 0x110ab0 test)
// with the dot through it 407 (1549 B, 282/166/39), with the dot left on the view 430 (1572 B); the dot's k and j
// through the facing pointer and i through the view 410 (1549 B, 278/155/34); k through the view, j and i through the
// facing pointer 432 (1573 B). Body unchanged.
// M3 lane 3 r302 (H2M_FAST with 0x265d30, MATCH each run; control 389 at 1563 B, aligned exact/register-masked 124/51):
// the view bound by `s_prop_view_fields *const &` for the facing pointer 395 (1568 B); the prop bound by
// `s_prop_node_view *const &` for the view block's six uses 401 (1571 B); lane 1 r147's lead re-measured (the facing
// pointer straight from the 0x25d740 call, no view local, the dot through it) 384 (1551 B, aligned 223/81: the prop
// takes retail's EBX with retail's `xor ebx, ebx`, but arg_0/facing ESI, actor EDI spilled, slot EBP, frame 0x44); on
// it a named `&field_2d` pointer for the tail 384, the prop lookup ahead of the clock 384, the facing pointer under the
// view's old name 384 (same code each); on it the prop left uninitialised and cleared in the no-prop arm 354 at 1550 B
// but aligned 225/84 (positional only: the rotation stays). Main's body with that prop clearing alone 370 (1563 B,
// aligned 124/51 unchanged: the NULL store moves from the entry into the else arm, away from retail's `xor ebx, ebx`
// ahead of the NONE test, and the next rows line up by position only; not kept). Body unchanged.
// M3 lane 12 r182 (link-time lab, 9 s a variant, 14 rows from our fast listing with registers masked 1; counts are
// lab aligned / register-masked rows against retail, base 138 / 50; body unchanged). The -0.4 dot through the facing
// pointer 184 / 45 (the listed 410 form: view and facing share one register with the in-place add, but that register
// is ESI and the slot takes EDI, retail the other way round); on it: the slot, the actor and the settings declared in
// three other orders 184, 184, 247; the dot written i, j, k 184 (same code); k and j through the view with i through
// the pointer 136 / 49 (compiles as the base: the i term is still read through the view and the pointer formed after
// it); the pointer declared after the copy vector 184. Dead-local phase scan (diagnostic) on the pointer form, K =
// 0..16: masked 45, 21, 35, 35, 36, 43, 25, 25, then repeating with period 8; on the base, K = 2..6: masked 33. At
// K = 1 the pointer form has retail's dot order (k, j, the add, then i) and retail's prediction block (the three
// components loaded and scaled in place); left there: the ESI/EDI exchange, the first product's operand side and the
// prediction's XMM numbering. Use counts do not decide ESI/EDI (diagnostic probes: one or two facing reads fewer, two
// slot reads more, one argument use fewer: ESI each time). No facing pointer at all (every read through the view)
// 297 / 59, the same at K = 1, 2, 3, 5, 6 (K = 1: 299 / 79). One-symbol natural forms on the pointer form: the unit
// index named for its four calls 187 / 27 (retail reads the field at each call); the rate named for both predictions
// 219 / 57; pointers to the actor's position or the prop's origin 184 / 45 (same code); the second prediction's scale
// in its own local 184 / 45 (same code); no direction pointer (the field at each use) 275 / 73.
// M3 lane 8 r232 (h2m fast with 0x265d30, MATCH each run; control 389 at 1563 B, aligned 124, register-masked 51; body
// unchanged). Colouring order read on main: the slot argument (priority 157) takes ESI and the actor (134) EBP as retail,
// then the direction pointer local_20 (73) and the view (44) both take EBX, and the prop is never coloured as a whole
// (its weighted cost is not positive), which is the spill into arg_1's home. On the listed dot3f lead (the first facing
// dot named through dot3f ahead of the facing pointer, re-measured 377 at 1549 B, masked 85 by this round's counter) the
// prop does take EBX; what turns the other three registers is one decision: the facing pointer (21 references,
// priority 176) is coloured ahead of the slot (157) and takes ESI, so the slot falls to EBP and the actor to EDI with a
// spill (frame 0x44). The pointer's 176 is 48 from the facing-dot block (its definition and three reads, six candidates
// referenced there), 36 each from the weight-dot and sign-dot blocks, 20 from the reversed copy and 12 + 18 + 18 from the
// three vector copies, less 12 for the blocks it only crosses; the slot's 157 is 222 less 65 for 31 crossed blocks. The
// slot goes first, and the pointer then takes retail's EDI, the actor EBP and the frame 0x40, once the pointer loses 20
// or the slot gains 20: two of the facing dot's reads counted on the view instead of the pointer would do it. Forms: the facing dot through the facing pointer 410 (re-measure; the pointer 176 again, the same
// rotation); the dot named ahead of the pointer through the view's fields 401 (1571 B, re-measure; it compiles as main,
// view EBX and a separate lea), with the copy vector declared first 401, as a named bool 415 (1581 B).
// M3 lane 13 r154 (H2M_FAST with 0x265d30, MATCH each run; kept form plain-checked with the file's 15 matched functions,
// 0x1acda0, 0x1b4560 and 0x265d30, all MATCH): KEPT 389 -> 280 (1557 B): the actor's unit index read once into
// `unit_index` ahead of the field_12 test and passed to both 0x110ab0 calls. Reading: retail's field_12 arm has
// `mov ebp, [ebp + 0x18]; push ebp` (0x1aa1f4): the index is a value the allocator colours (it takes the actor's
// register, free again there), not a temporary of the call expression; the facing arm reads it again for its call.
// Left: retail reads the field at each call (ours once, in EDI), the prop pointer in arg_1's home (retail EBX), the
// view in EBX with a separate `lea` for the facing pointer, and the prediction rows' XMM numbering. Forms: a one-use
// local for the field_12 arm's call only 394 (1567 B, but aligned 61 against main's 124: the entry, that call, the
// copies' scratch registers and the weight's XMM4 then are retail's); one-use locals at both calls 381 (1560 B); the
// sibling form `!function_110ab0(unit_index = actor->unknown018)` at both calls 381; `long const` 280 (same code);
// LEAD 262 (1555 B, not kept: a steering form): an inline function taking the index by value (`return
// function_110ab0(unit_index);`) at both calls, or one taking the actor with the index read into a local inside it
// (262 each; the same without that local 389); with it the -0.4 dot through the facing pointer 355 (1550 B), as
// `dot3f(local_8, &actor)` 371 (1549 B), as `dot3f(&view->unknown2c, &actor)` 364 (1549 B), with the two planar
// copies member by member 282 (1553 B). On the kept body: that dot3f 370 (1558 B), that with both member-wise planar
// copies 371, the copies alone 363. Allocator reading on the dot3f form: the facing pointer ranks 176 and the slot 158,
// so the pointer takes ESI; the pointer's 176 counts six values in the facing-dot block and in the 0.8 arm's copy
// (the copied dwords are values because the planar copies read them later); with the planar copies member by member
// the actor (154) and the slot (146) go first and the pointer takes EDI as retail, but the copies then cost bytes.
// The 0x40 frame and settings home agree. The optional prop still spills into the input slot.
// Native prop datum/node lookup 389/389, one prop-index read 395/395, null in the absent arm 370/370,
// conditional distance limit 395/395. NOT kept: retail zeros EBX before the presence test. The absent-arm
// forms move the zero and leave the spill. The typed receivers alone tie.
// M3 lane 13 r156 (H2M_FAST with 0x265d30, MATCH each run; control 280, aligned 101 / register-masked 44). Allocator
// reading: the prop pointer is split into pieces and never coloured as a whole (live through the field_12 logic with
// few referencing blocks), so it spills to arg_1's home where retail holds it in EBX from the NULL to the 0.8 test; the
// facing pointer (priority 152) takes EDI over the dot and arms, so the view falls to EBX with a separate `lea` where
// retail forms the facing pointer in place (`add edi, 0x2c` between the dot's j and i reads). Forms: the unit index
// as a local inside the field_12 arm only, the facing arm reading the field at its call 394 (1567 B, but aligned 61 /
// masked 29: both 0x110ab0 calls then retail's, EBP for the field_12 one; the 18 extra bytes are the prop's spill
// stores and reloads); on that, the -0.4 dot through the facing pointer 403 (frame 0x44), its i term alone through the
// pointer 401 (1572 B, masked 24; on main 385); the prop's NULL assigned in the absent arm 375 (1567 B, aligned 61; on
// main 266 at 1561 B, aligned 101 / masked 44 as main: positional only, and an initialiser moved into a branch, so
// match-only); the facing pointer formed right after the view with the dot through it 407 (frame 0x44; on main 406).
// Body unchanged.
// M3 lane GA r12 (fast with 0x265d30 and 5 matched file peers, all MATCH; control 280 at 1557/1549 B, al 101, mk 36; 34
// distinct trials, body unchanged): on main (280): 0.8-arm `local_7->unknown2c` copy 280, `memcpy` planars 280, `dot3f` at
// 2nd/3rd dots 280, zero-goto `bool submit` 280 (all same code); planar1/planar2 member-wise 313/304; `field_15` if/else
// 294; `vector3d_from_points3d` prediction helpers 342; arm-1 view reads 387 (mk 32). On `dot3f` lead (377 at 1549 B, fr
// 0x44, al 214, mk 44): `0.8`-arm view copy / `memcpy` planars / all-3 `dot3f` / all-3 view copies / zero-goto 377 each;
// `i,j,k` pred 376 (al 205); `vector3d_from_points3d` pred helpers 376 (al 198, mk 38); single planar1/planar2 member-wise
// 386/386; both planars member-wise 310 (1553 B, +0x14, fr 0x40, al 180, mk 43: recovers `prop=EBX`, `arg_0=EDI`,
// `facing=EDI` with `add edi, 0x2c`, swapping only `actor=ESI`/`slot=EBP`); `0.8`-arm member-wise copy 407 (1551 B, al 191,
// mk 29); `field_15` if/else 377; arm-1/arm-1+2 view reads 435/435 (mk 32); no `local_8` 384 (+ all-3 `dot3f` 431); late
// `local_8` in `else` 429; no `local_20` 414 (1525 B, fr 0x40); early return 394; `field_12`-only `unit_index` + `0.8` view
// / `memcpy` / `field_15` if/else 400/400/387; main `unit_index` + `dot3f` + `memcpy` 410; pointer dot + view / `memcpy` 410/410.
// M3 lane 6 r248 (H2M_FAST with 0x265d30, MATCH each run; control 280 at 1557 B; body unchanged): the allocator splits
// the prop pointer and leaves the piece that spans the field_12 logic in memory (its weighted cost is not positive),
// while the unit index holds EDI across the two view calls, so the view falls to EBX. Forms: the unit index at all five
// uses (both 0x110ab0 calls, 0x10f340, 0xe6900 and the submit call) 375 (1562 B); the index and its two arms in their own
// braces 280 (same code); the index declared above the prop pointer 417 (1576 B); the field_12 arm reading the field and
// the facing arm declaring the index ahead of the view calls for all four of its uses 378 (1565 B), declared after the
// view calls 407 (1572 B); the clock read at its one compare instead of a named local 356 (1555 B).
// M3 lane 15 r153 (H2M_FAST with 0x265d30, MATCH each run; control 280, aligned 166 / stack-masked 68 / register-masked
// 23). Allocator reading on main: the slot (161) takes ESI, the facing pointer (152) EDI and the actor (128) EBP as in
// retail, but the view is a candidate of its own that overlaps the facing pointer, takes EBX and so splits the prop
// pointer; a forced-ranking search (12 links) found no single decision that lowers the count. Forms: the unit index read
// at both 0x110ab0 calls (no local) with the -0.4 dot through the facing pointer 410 (1549 B, frame 0x44); with the facing
// pointer straight from the 0x25d740 call 384 (retail's `xor ebx, ebx` prop and threaded field_12 test, but the facing
// pointer then ranks 182 over the slot's 158 and takes ESI); with the prop's NULL in the absent arm 370 (1563 B); pointer
// dot plus absent-arm NULL 383; the facing pointer from the call plus both planar copies member by member 298 (1559 B:
// prop, threading and the slot / facing / actor registers all retail's; left the in-place add right after the call, the
// dot summed k, i, j, and float copies where retail moves integers), with only the 0.866 copy member by member 390;
// pointer dot with both / first / second copy member by member 314 / 407 / 407. Body unchanged.
// M3 lane 14 r164 (H2M_FAST with 0x265d30, MATCH each run; control 280 at 1557/1549 B, difflib-aligned 101). Forms on
// the prop pointer's definition (retail `xor ebx, ebx` ahead of the index test, then the node in EBX throughout): one
// conditional definition `local_3 = index != NONE ? prop_node_get(index) : NULL` 429 (1570 B); that with the first block
// tested on the pointer 431 (1574 B); the NULL and the lookup kept and the first block tested on the pointer 425 (1574 B);
// the unit index read at the top of the outer test 417 (1576 B); the distance limit given its maximum in an else arm
// instead of its initialiser 382 (1563 B). Body unchanged.
// M3 lane 3 r321 (H2M_FAST with 0x265d30 MATCH; control 280 at 1557 B, register-masked aligned 35 rows of 411). Retail
// reads the unit index from the actor at each 0x110ab0 call (`mov ebp, [ebp+0x18]` in the field_12 arm, `mov eax,
// [ebp+0x18]` in the facing arm); with that and the first facing dot as `dot3f(&local_7->unknown2c, &local_0->unknown290)`
// in the condition (414, 1549 B, re-measured) the dot is retail's to the instruction, because the helper's pointer
// temporaries are numbered after every named symbol and the view's after the actor's, so each product sorts view-first.
// Allocator ledger on that form: the view-and-facing candidate ranks 176 (four references in the dot block, weight 6)
// and the slot 157 (222 of references less 65 for 31 blocks it only crosses), so the facing pointer takes ESI, the slot
// EBP and the actor EDI with a spill (frame 0x44). A forced-ranking search (40 links) found the one decision that
// separates the two: the facing candidate in EDI gives retail's frame and registers (the search's best 293 on its own
// positional scale, 14 rows of other differences left: scratch registers at the two unit-index reads, the weight dot's
// operand sides, the second prediction's store order). Retail's weight dot is facing-first (`movss xmm4, [edi+8];
// mulss xmm4, [ebx+8]`), which under the same ranking needs the facing operand numbered after the velocity pointer,
// as a helper's pointer temporary is. Forms: `dot3f(local_8, &local_0->unknown290)` in the condition 412 (1549 B, the
// same rotation); the actor's facing through a named pointer for the first dot, declared ahead of the view calls 277
// and at the dot 276 (a gain of 3-4, not kept: the k and j products turn view-first, the i product follows the two
// pointers' numbers), without the unit-index local 395 / 395, declared at the top of the block 395; diagnostics: the
// dot's i term through the facing pointer with k and j through the view, the actor through the named pointer 402
// (1573 B), without the pointer 392, with the unit-index local 385 (the i read folds back onto the view each time and
// the facing pointer is formed after it, so the view keeps EBX). Open: what puts the slot ahead of the facing pointer
// in the colouring order (20 points), with every reference of the two already matching retail's. Body unchanged.
// M3 lane 5 r258 (fast screen with 0x265d30, MATCH each run; control 280 at 1557 B): the facing pointer declared ahead
// of the 0x110ab0 call 421 (1565 B); the slot parameter typed as the slot record, without the renaming local, 344
// (1552 B); the alignment weight as a ternary 313 (1554 B); the distance limit chosen by a ternary inside the field_12
// test 382 (1563 B); the facing arm's call reading the unit index from the actor, the local kept for the field_12
// arm 280 (same code: the read is merged into the local). A forced-ranking search (30 priority, cut, pick and flag
// decisions, the prop pointer's cuts included) has no single decision below 280. Body unchanged.
// Sharing the final planar projection ties at 280. Carrying a selected direction pointer scores 354,
// also selecting the near arm by pointer 370, and admitting requests through the nullable direction 354.
// All three give a 0x4c frame. Publishing the selected mode at the join scores 375, or 373 with eligibility
// tested on that mode. Using the request for angle-test scratch scores 335 and vector3f_assign for both
// predictions 343. The prop still spills at the index test where retail clears EBX.
// M3 lane 6 r265 (fast screen with 0x265d30 and 0x25d740, both MATCH; control 280): the absent-prop arm first 286
// (1556 B); the prop pointer's NULL declared at function scope ahead of the outer test 262 (1561 B, but the first
// difference moves to +0x9 and aligned rows rise 101 -> 133, the actor result taking EBX; positional only, and a moved
// declaration); the distance test as `limit < prop->unknown28` 280 and `else if (local_3 != NULL)` 280 (same code
// each); the prop lookup ahead of the clock and limit locals 285. Body unchanged.
// M3 lane 15 r169 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control
// 280). The prop pointer's NULL at function scope re-measured 262 (1561 B), but its full-operand alignment falls (301
// equal rows of 411 against main's 338), so not a gain. Forms: the three exits to the final calls as `break` out of a
// `do { } while (false)` around the facing arm's body instead of the label 280 (the same code); the first prediction's
// rows in i, j, k order 343 (1554 B); the second prediction's scale in a local of its own 280; the alignment weight's
// dot and the direction test through dot3f 280 / 280 (the same code each). Body unchanged.
// M3 lane 12 r214 (fast screen with 0x265d30, MATCH each run; control 280): the -0.4 dot through the facing pointer 413
// (1562 B); lane 3 r321's form (the unit index read at each call, the first dot as `dot3f(&local_7->unknown2c,
// &local_0->unknown290)`) re-measured 414 at retail's 1549 B. Allocator ledger on it: the facing candidate 176 against
// the slot 157; in the dot block it counts its definition and all three reads (cost 8 x 6 candidates, 48), although
// the k and j reads are emitted through the view before the in-place add; counted as the view's (cost 4, 24) it would
// fall to 152, under the slot. Forms on the 414 form: the alignment weight's dot and the direction test through dot3f
// 414 (same code); the prop pointer's NULL at function scope 400 (1560 B); the dot named ahead of the facing pointer's
// definition 377 (the ledger unchanged: the helper's pointer and the facing pointer are one value). Body unchanged.
// M3 lane 12 r217 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control
// 280, aligned 101, masked 41). Ledger on main: the prop pointer ranks 18 (8 references, 17 blocks crossed unreferenced),
// so EBX goes to the view pointer (44) and EDI to the facing value (152); retail clears EBX for the prop and keeps it
// there. Forms: the field_12 arm reading the unit index from the actor with the local kept for the facing arm 280
// (same code); LEAD, match-only (a declaration moved into a branch): the unit-index local declared in the facing arm
// only, the field_12 arm reading the actor, 394 at 1567 B but aligned 63 and masked 26 (retail's field_12 arm and
// facing call; left: the prop's home, the view in EBX and the facing pointer formed after the dot); on it the first dot
// as `dot3f(&local_7->unknown2c, &local_0->unknown290)` 362 (1550 B, aligned 191, masked 25) and as
// `dot3f(local_8, &local_0->unknown290)` 366 (1551 B); no unit-index local, read at both calls, 389 (1563 B). Body unchanged.
// M3 lane 3 r340 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control 280
// at 1557 B, aligned 101). Retail keeps the prop pointer in EBX from its NULL to the 0.8 test and the view pointer in
// EDI; ours spills the prop (its weighted cost falls to zero or below once the first candidates are coloured) and gives
// EBX to the view. Forms: the unit-index local read ahead of the prop block 417 (1576 B, aligned 76: the field_12 arm's
// call reads the actor as retail, the prop still spilled); the field_12 test inverted with the prop test nested in it
// 389 (1563 B); the limit's largest-float start after the prop lookup 280, the entry tests as an early `return false` 280, the
// absent-prop arm's two stores in the other order 280 (the same code each). Body unchanged.
// M3 lane 5 r281 (screened with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00 in the image; control
// 280). Lane 12 r217's lead re-measured 394. Forms: the -0.4 dot written actor field first in each product 280 (same
// code), on the lead 394 (same code); the prop pointer's NULL assigned in the absent-prop arm with no initialiser 266
// (1561 B: the early clear goes and a store of 0 plus a reload are added in that arm; positional only, aligned one row
// worse), on the lead 375; on the lead, the -0.4 dot's i term through the facing pointer 401 (the 0.8 arm's identity
// copy and its sete take retail's registers, but the i read folds back onto the view and the facing pointer is still
// formed after the dot). Body unchanged.
// M3 lane 7 r265 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control
// 280). Allocator reading on lane 3 r321's form (the unit index read at each call, the first dot through dot3f; 414 at
// 1549 B): the view and the facing pointer share one register and the prop pointer keeps EBX as in retail; what is
// left is the order, the facing pointer ranked 176 (the first dot's block 48 at six candidates, the two velocity
// blocks 36 each) above the slot (157), where retail needs it between the slot and the actor (120). Forms: the 0.8
// arm's copy read through the view 280, on the 414 form 414 (the same code each); the slot parameter typed as its
// record without the renaming local 344 (1552 B), on the 414 form 411 (the roles move round: actor EDI, slot EBP);
// no facing-pointer local, every facing read through the view, 296 (1561 B); the first arm's two negated components
// read through the view 387 (1562 B). Body unchanged.
// M3 lane 7 r268 (h2m fast with 0x265d30, MATCH each run; control 280, register- and offset-masked aligned 41).
// Allocator ledger on lane 3 r321's 414 form: the facing candidate 176 (the -0.4 dot block 48 at six candidates, the
// weight and direction dots 36 each at six, the three copies 12, 18 and 18, less 12 over eight blocks it only
// crosses), the slot 157 (222 less 65 over 31 blocks), the actor 120; the facing pointer has to lose about 20 to fall
// between the slot and the actor as in retail. Combinations of the recorded leads: the dot3f dot, the unit index read
// at each call and both planar copies member by member 305 (1549 B, masked 50); the dot3f dot, the index at each call
// and the prop's NULL in the absent arm 389 (1536 B); the facing pointer straight from the 0x25d740 call with the
// member-wise copies 419 (1573 B), plus the index at each call 298 (1559 B, masked 39), plus the absent-arm NULL instead
// 439 (1590 B). Body unchanged.
// M3 lane 6 r287 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run;
// control 280 at 1557 B, aligned unmatched rows 101, register-masked 41). Forms: every facing read through the view
// with the unit index read at each call, no facing pointer, 392 (1564 B); that with the first dot through dot3f 386
// (1558 B); the index at each call with the first dot named ahead of the facing pointer through the view's fields 401
// (1571 B); the pointer assigned inside the dot's i term 392 (1568 B); the k and j terms in a statement of their own
// ahead of the pointer 402 (1573 B): in all three the pointer's definition is still the first thing in the dot block,
// so the view and the pointer overlap and take two registers, and no statement order moves the definition behind the
// k and j reads. Lane 3 r321's form with both planar copies member by member re-measured 305 (1549 B): the ranking
// turns to actor 150, slot 145, facing 132; only the angle test's copy or only the request's copy member by member
// 406 each (1549 B). The angle test's dot written i term first 276 (1557 B, aligned 97, masked 39: retail's operand
// sides for that dot; a gain of 4, not kept). The index at each call re-measured 389 (1563 B); lane 12 r217's lead
// 364 (1560 B, aligned 91, masked 42), with the first dot through dot3f 362 (1550 B, aligned 191, masked 25; ranking
// facing 176, slot 156, actor 122), with the i-first angle dot 364 (masked 40); on the 362 form the two planar
// copies, the three facing copies or all five as block copies 362 each (same code).
// Allocator reading: 44 of the facing candidate's 176 points come from two integer candidates for the copy vector's
// first two components (defined at the four copies into the vector, read by the two planar copies), which raise the
// candidate count of the three facing-copy blocks and of the 0.8 arm; float copies remove them but are not retail's
// (it moves integers). The slot and the actor can only take ESI or EBP (EDI is 0xe6900's register argument, EBX
// 0x1a9d80's and 0x1a9e00's), so retail's roles need the slot coloured ahead of both the actor and the facing
// pointer: 21 points on the 362 form. Retail keeps arg_0 in EDI across the field_12 arm and the absent-prop path
// (their jumps land behind the EDI reload), which only the forms without the hoisted index local reproduce, and its
// 0.8-arm copy takes ECX, EDX, EAX because the field_12 arm's index read reuses EBP. Body unchanged.
// M3 lane 6 r289 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH each run; control
// 280 at 1557 B). Allocator reading on main: the prop pointer's main piece is left uncoloured (its weighted cost falls
// to zero over the blocks it only crosses), so it lives in the second argument's home where retail holds it in EBX
// from a NULL start. Forms: the prop pointer declared with its NULL at the function top 262 (1561 B, first +0x9: the
// roles swap, the definition pointer takes EBX and the prop pointer a frame home; a moved declaration, not kept); the
// unit index read at the arm's call and named in the other arm 364 (1560 B); the prop lookup ahead of the time and
// limit locals 285; the NULL assigned in the no-prop arm in place of the declaration's initialiser 266 (1561 B, the
// pointer still spilled; an initialiser moved into a branch, not kept); that NULL added to the arm with the
// initialiser kept 266 (same code). Body unchanged.
// M3 lane GC r7 (24 compiled fast trials with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0
// and 0x1aa750, all MATCH each run; control 280 at 1557/1549 B, al 73, mk 23; body unchanged). On main:
// point_offset_along_vector + vector3d_from_points3d predictions 342 (1554 B); prop_node_state/prop_node_view 280;
// weight zero in else 313 (frame 0x3c); single fallback copy 381 (1535 B); direct final return expr 287 (1576 B);
// two-use planar pointer 280. On direct-unit + dot3f (414 at 1549 B, frame 0x44, al 192, mk 37): point_offset
// predictions 413 (1549 B, mk 33); prop helpers 414; weight zero in else 418 (1534 B, frame 0x40); late local_8 in
// else (+ all dot3f) 424/424; all-3 copies via view 414; arm1 RHS scale + i-first angle + sep scale2 414; two-use
// planar pointer (late/early) 414/411 (mk 22); dst pointer for 3 facing copies 377 (mk 29); split local_1/local_2
// 414; no local_20 412 (1527 B, frame 0x40); local_14 member copy 389; arm2 vector3f_assign diag 407; outer local_14
// 414; single fallback copy in else 312 (1513 B, frame 0x40, al 84: drops facing below slot and recovers all four
// retail callee-saved registers ESI=slot, EBP=actor, EBX=prop, EDI=arg_0/view/facing with add edi, 0x2c). On C3
// (facing-arm unit_index + dot3f): point_offset predictions 357 (1549 B, al 183, mk 22); two-use planar pointer 362
// (1550 B, al 166, mk 15: lowest masked diff, only the ESI/EBP/EDI rotation and 4 pred2 loads remain).
// M3 lane GA r74 (28 compiled fast trials across 2 batches with 14 peers including 0x265d30, 0x25d740, 0x25d690,
// 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60, 0x1f4280 all
// MATCH; control 280 at 1557/1549 B, fr=0x40; body unchanged). On HEAD: planar 2D dot i*x+j*y 276 (-4, under keep bar,
// + bool submit 276 same code; + dot3f 382, + all dot3f + pred2 helpers 373); drop local_8 296 (fr=0x44); if/else
// field_15 294. On direct-unit (no hoisted unit_index): drop local_8 392; if/else field_15 317 (1565 B, fr=0x40);
// + switch(field_15) 320; bool submit (no goto local_15) 395 (1568 B, fr=0x40, mk 27, tail lines match retail); early
// return entry guard 389; single-exit bool result 409 (fr=0x44); float planar copies both/local_16/local_17 412/397/396
// (+ pred2 helpers 417); float arm2 copy 396 (mk 26). On direct-unit + dot3f (414 at 1549/1549 B, fr=0x44, prop in EBX
// and add reg, 0x2c as retail): if/else field_15 398 (1549 B); bool submit 411 (1549 B, mk 31, exact retail field_12/
// null-prop/110ab0 jump targets and tail); + if/else field_15 410; switch(field_15) 414; early return guard 414; all
// dot3f without local_8 435; direct arg_1 cast + submit 414; all dot3f + pred1/pred2 helpers + planar dot + submit 412;
// field_15 = 0 then if(field_16) 410; C3 + dot3f + submit + if/else 409. Facing still outranks slot on the 1549 B form
// (ESI/EBP/EDI rotation, actor spilled -> fr=0x44).
// M3 lane 2 r197 (h2m fast with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030,
// 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and 0x1f4280, all MATCH; control 280 at 1557 B, the instruction counts equal at
// 411 and 44 rows unequal with registers masked; the allocator leaves the prop pointer uncoloured, its weighted cost not
// positive). On main: the weight dot written view-pointer-first 280 (same code); the facing arm entered on the prop
// index (`local_0->prop_index != NONE`) in place of the pointer test 391 (1567 B). On lane 3 r321's form (the unit index
// read at each call, the first dot as `dot3f(&local_7->unknown2c, &local_0->unknown290)`), re-measured 414 at 1549 B: the
// dot's operands swapped 414 (same code); no facing pointer, each use read through the view 386 (1558 B). Body unchanged.
// M3 lane 16 r238 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control 280
// at 1557 B, aligned 101, register-masked 41). Allocator reading on main: the slot 161 (ESI), the facing pointer 152 (EDI),
// the actor 128 (EBP), the direction pointer 73 (EBX in the far arm) and the view 44 (EBX); the prop pointer's main piece
// and arg_0's piece after the join stay uncoloured (weighted cost not positive), where retail reloads arg_0 into EDI at the
// join. Forms: the facing pointer formed from the view call with the -0.4 dot through it 362 (1549 B); the direction
// pointer declared right after the datum lookup 394 (1568 B), with the facing pointer from the call 360 (1555 B); the
// unit index named in the facing arm only with the facing pointer from the call 363 (1554 B), with the early direction
// pointer 382 (1571 B). Body unchanged.
// M3 lane 3 r359 (fast screen with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH; control
// 280 at 1557 B). GC r7's C3 form (the unit index named in the facing arm only, the -0.4 dot through dot3f, a two-use
// planar pointer) re-measured 362 (1550 B). Forms: the three facing copies as memcpy 280 on main and 362 on C3 (the same
// code each); the copy vector declared ahead of the facing pointer on C3 362 (same code); a one-use unit-index local in
// the field_12 arm as well, on C3 372 (1549 B: that arm then reads the index into the actor's register, as retail
// does), and without the facing-arm local 362. Allocator reading on the 372 form: the facing pointer 176 (the dot block
// 48, the 0.8 arm 36, the first prediction block 36, the first arm 20, the two fallback copies 18 each) against the
// slot 158, so the facing pointer takes ESI, the slot EBP and the actor EDI (spilled, frame 0x44). The search's best is
// the facing pointer in EDI, 199 at frame 0x40 (230 on the C3 form). 36 of the facing pointer's points come from the
// two integer candidates for the copy vector's first two components (the 0.8 arm and both fallback copies); without
// them it would rank about 140, under the slot. Body unchanged.
// M3 lane 2 r204 (fast screen; control 280 at 1557 B). Allocator reading on lane 3 r321's form (414 at 1549 B): the
// facing pointer 176 is coloured ahead of the slot 157 because two integer values for the copy vector's first two
// components (defined at the four copies into it, read by the two planar copies) raise the candidate counts of the 0.8
// arm and both fallback copies; with the slot coloured first (facing 156 or slot 177, the best of a forced-ranking
// search) it is 293, the weight and prediction rows' XMM choices and operand order and two scratch choices staying. On
// main the search's best single decision is the view pointer left in memory, 218 (the prop pointer then in EBX from its
// NULL). Operand ranks: the weight dot's k and j products sort by the pointers' first-mention numbers (facing 12 below
// direction 17, so the direction load goes first where retail loads the facing first); the prediction rows' j and k
// loads rank through address temporaries whose numbers do not follow declared locals (the k row's ranks lowest, so the
// scale goes first there), and unused locals or float parentheses ahead of them do not move it. Forms: the slot alias
// declared first 280, on the r321 form 414 (same code each); the weight dot as dot3f with the direction or the facing
// pointer first 280 (same code); the direction pointer declared bare ahead of the facing pointer or at the top 280
// (same code); the facing pointer first mentioned in the far arm with the near arms reading the view 343 (1552 B), on
// the r321 form 429 (1571 B); the weight dot as dot3f of the datum's and view's addresses 282 (1555 B), of the
// direction pointer and the view's address 383, of the view's address and the direction pointer 383, of the datum's
// address and the facing pointer 386, on the r321 form 419 (1535 B) and 411; every facing read through the facing
// pointer, the -0.4 dot written out 413 (1562 B) or through dot3f 370 (1558 B), with the unit index read at each call
// 410 and 412 (1549 B each). Body unchanged.
// @retail 0x1aa0d0
bool __stdcall function_1aa0d0(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_1aa0d1 *local_1 = (s_1aa0d1 *)function_1e4f90(arg_0);
	s_1aa0d0 *local_2 = (s_1aa0d0 *)arg_1;
	if (local_1 && !local_2->field_13 && !local_2->field_14 && !local_2->field_2d)
	{
		s_prop_node_view *local_3 = NULL;
		if (local_0->prop_index != NONE)
		{
			real local_4 = (real)g_510c54->game_time;
			real local_5 = 3.402823466e+38f;
			local_3 = prop_node_get(local_0->prop_index);
			if (!local_2->field_12)
			{
				if (!local_0->unknown225 && !function_1e2030(arg_0))
					local_5 = local_1->field_10;
				if (!local_0->unknown225 && function_1e2030(arg_0))
				{
					if ((local_3->unknown28 > local_5 && function_1e2030(arg_0)) ||
						local_4 >= (real)(local_2->field_c + function_1469f0(local_1->field_14)))
						local_2->field_14 = true;
					else
						local_2->field_2c = true;
				}
				else
				{
					local_2->field_14 = false;
					local_2->field_2c = true;
				}
			}
		}
		else
		{
			local_2->field_2c = false;
			local_2->field_14 = true;
		}
		long unit_index = local_0->unknown018;
		if (local_2->field_12)
			local_2->field_13 = !function_110ab0(unit_index);
		else if (local_3)
		{
			s_1aa0d2 *local_6 = (s_1aa0d2 *)function_25d690((s_prop_datum *)local_3);
			s_prop_view_fields *local_7 = (s_prop_view_fields *)function_25d740((s_prop_node *)local_3);
			if (!function_110ab0(unit_index))
			{
				vector3f const *local_8 = &local_7->unknown2c;
				vector3f local_9;
				if (-0.4f > local_7->unknown2c.k * local_0->unknown290.k + local_7->unknown2c.j * local_0->unknown290.j + local_7->unknown2c.i * local_0->unknown290.i &&
					local_1->field_c > local_3->unknown28 && !local_0->unknown264 &&
					function_10f340(local_0->unknown018, 0x7000101, 0xa0005b9) && !local_2->field_16)
				{
					local_2->field_15 = 1;
					local_9.i = -1.0f * local_8->i;
					local_9.j = -1.0f * local_8->j;
				}
				else if (0.8f > local_3->unknown28)
				{
					local_9 = *local_8;
					local_2->field_15 = local_2->field_16 ? 2 : 0;
				}
				else
				{
					vector3f const *local_20 = &local_6->field_1c;
					real local_13;
					real local_10 = 0.0f;
					real local_11 = magnitude3d(local_20);
					if (local_11 > 0.0f)
						local_10 = (1.0f + (local_8->k * local_20->k + local_8->j * local_20->j + local_8->i * local_20->i) / local_11) * 0.5f;
					real local_12 = (real)local_2->field_30 * g_510c54->rate * local_10;
					local_9.j = local_20->j * local_12 + local_6->field_4.y - local_0->position.y;
					local_9.k = local_20->k * local_12 + local_6->field_4.z - local_0->position.z;
					local_9.i = local_20->i * local_12 + local_6->field_4.x - local_0->position.x;
					if (0.0f > local_8->k * local_9.k + local_8->j * local_9.j + local_8->i * local_9.i)
					{
						local_9 = *local_8;
						local_13 = 0.0f;
					}
					else
					{
						local_13 = function_30bf0(&local_9);
						if (local_13 == 0.0f)
							local_9 = *local_8;
					}
					if (local_2->field_34 > local_13)
						local_2->field_15 = local_2->field_16 ? 2 : 0;
					else if (local_2->field_38 > 0.0f && !local_2->field_16)
					{
						vector3f local_14;
						local_12 = (real)local_2->field_32 * g_510c54->rate * local_10;
						local_14.i = local_20->i * local_12 + local_6->field_4.x - local_0->position.x;
						local_14.j = local_20->j * local_12 + local_6->field_4.y - local_0->position.y;
						local_14.k = local_20->k * local_12 + local_6->field_4.z - local_0->position.z;
						if (!(local_2->field_38 > function_30bf0(&local_14)))
							goto local_15;
						local_2->field_15 = 3;
						local_9 = local_14;
					}
					else
						goto local_15;
				}
				if (!local_2->field_2e && (local_2->field_15 == 0 || local_2->field_15 == 2 || local_2->field_15 == 3))
				{
					point2f local_16 = *(point2f *)&local_9;
					if (normalize2d(&local_16) > 0.0f && 0.866025388f > local_0->unknown290.j * local_16.y + local_0->unknown290.i * local_16.x)
						goto local_15;
				}
				s_unit_request local_17;
				memset(&local_17, 0, sizeof(local_17));
				local_17.type = 0x1a;
				local_17.type1a.unknown4 = local_2->field_15;
				*(point2f *)(local_17.arguments + 4) = *(point2f *)&local_9;
				local_17.type1a.unknown6 = true;
				point2f *local_18 = (point2f *)(local_17.arguments + 4);
				if (normalize2d(local_18) == 0.0f)
				{
					*local_18 = *(point2f *)&local_0->unknown290;
					if (normalize2d(local_18) == 0.0f)
						*local_18 = *g_468778;
				}
				if (function_e6900(local_0->unknown018, &local_17))
				{
					unit_submit_entry_request(0x12, NONE, local_0->unknown018, 0xd, NULL);
					local_2->field_12 = true;
				}
			}
		}
	local_15:
		if (local_2->field_12)
		{
			local_2->field_2d = false;
			function_1f4280(arg_0);
		}
		else
			function_1a9d80(arg_0, local_1->field_c, &local_2->field_2c, &local_2->field_2d);
		if (!local_2->field_12)
			function_1a9e00(arg_0, local_1->field_c, local_2->field_2d);
		if (!local_2->field_14 && !local_2->field_13 && !local_2->field_2d)
		{
			return true;
		}
	}
	return false;
}

bool function_25d9b0(long arg_0);
bool function_fa1a0(real arg_0, real arg_1, point3f const *arg_2, point3f const *arg_3,
	real *arg_4, real const *arg_5, real const *arg_6, bool arg_7, vector3f *arg_8,
	real *arg_9, real *arg_10, real *arg_11, real *arg_12, real *arg_13);

struct s_1aab50
{
	byte field_0[0x10];
	real field_10;
	real field_14;
	real field_18;
	real field_1c;
	real field_20;
	real field_24;
	real field_28;
	real field_2c;
};

static __forceinline long real_to_long(real value);

// MiniMax D (11-20, run 131): no new form, no lower score (382): the else arm spelled as `return false;` folds the result byte away and shrinks the frame to 0x54 (508), so the shared exit with the result byte in its stack slot stays; the false exit still lands after the main exit instead of at 0x1aac35, and the helper retail keeps out of line (0x25d740, in another file) is expanded here: BLOCKED-BY 0x25d740.
// MiniMax G (11-20): no new form, no lower score (382): the false exit still lands after the main exit instead of at 0x1aac35, and 0x25d740 stays expanded here where retail keeps it out of line.
// MiniMax G (11-18): no new form, no lower score (382): our false exit already has retail's own epilogue (xor al, al;
// pop ebp; add esp, 0x58; ret 8), but it is emitted after the true exit instead of at 0x1aac35; giving the else
// branch its own return - `return false;` and `local_2 = false; return local_2;` - folds the result byte away and
// shrinks the frame to 0x54 (508 both times), while retail keeps that byte at [esp+0x13], set to 1 and reloaded at
// the exit, so both spellings are restored.
// MiniMax G (11-18): no new form, no lower score (382): retail's false exit (xor al, al; pop ebp; add esp, 0x58;
// ret 8) still lands after the main exit instead of in the middle of the body, and every early-exit spelling folds
// the result byte away (508); the body keeps its float chain, where retail evaluates the dot product in a
// different order. The permuter's best variant only moves 0.5f into a local (381, a gain of one under the keep
// bar, and a local holding only a constant), so the body stands.
// MiniMax H (11-18): no new form, no lower score (382): the velocity block's orders are retail's (the rate first and
// then the prediction, the dot in the k, j, i order with the length after the sum, and the half applied last), so
// what still differs is the false exit's place, the facing pointer that retail forms late through the view pointer
// in EAX, and the view helper retail keeps out of line (0x25d740, in another file): BLOCKED-BY 0x25d740.
// MiniMax E (11-20): no new form, no lower score (382): the false exit still lands after the main exit instead of at 0x1aac35 and 0x25d740 stays expanded here where retail keeps it out of line; 0x25d740 lives in src/unknown_25d690.cpp, which this lane may not edit, so the difference is not reachable from this file.
// score 23 (was 382): m3 lane 9 r134 (fast; the stacked score lines below merged into this one note): the
// M3 lane 15 r124 (H2M_FAST with 0x25d740, MATCH each run; control 382, 21 calls = retail's): today's body already keeps
// 0x25d740 a call; left are the false exit's place and the actor/facing ESI hand-over in the velocity block. The result
// preset false at its declaration with the else arm kept 382 (same code); the view read through a const reference for the
// facing address 397 (1905 B); no facing pointer, the facing field read off the view at each use 517 (1945 B); the view
// pointer declared ahead of the prop state 382 (same code); the computed entry result re-measured 508 (1921 B, 20 calls).
// M3 lane 4 r230 (fast with 0x25d740/0x25d690, both MATCH; control 382, difflib-aligned 155, register/offset-masked 86).
// On today's tree the early `return false` for the three flags keeps 0x25d740 out of line (still a call) but folds the
// result to `mov al, 1` (frame 0x54) and leaves the false exit last: 508 (re-measure); retail keeps the multi-valued
// result in its byte across the inlined conversion asm. The result's true store moved to the `local_7` label 419 (masked
// 88); that with the early return 508; the speed test as `local_4->unknown28 < 0.8f` 382 (same code), with the early
// return 508; the view pointer declared const 382 (same code); local_11 declared before local_10 382 (same code).
// Round 127 (m3 lane 10, fast with 0x25d740 and 0x25d690; control 382, aligned 83): the computed result as
// `!(f13 || f14 || f2d)` with `if (local_2)` 508 (1921 bytes, aligned 122); that with the facing pointer formed after the
// first dot (that dot read off the view) 566 (1966 bytes); the facing pointer after the first dot alone 494 (1918 bytes);
// the result preset true and cleared by the three flags, then `if (local_2)` 522 (1904 bytes); the rejection as
// an early `return false;` ahead of the unchanged body and result 508 (1904 bytes, aligned 95, frame 0x54, 0x25d740
// expanded). Retail's shape is that early return: the site is then one test warmer and our link expands 0x25d740 there.
// prop view through the existing prop_node_view wrapper 382 (same code); the computed entry result with that
// wrapper 508 (1921 bytes, frame 0x54: 0x25d740 still expands under the computed result); the result preset
// true with the false arm last 397 (the true store hoists above the entry tests); `return local_2 != false;`
// 438 (1925 bytes); the entry test as `!(f13 || f14 || f2d)` 382 (same code). Still BLOCKED-BY 0x25d740: the
// computed result threads retail's false exit but our link then expands the view getter.
// MiniMax H (11-13): no new form, no lower score (382): retail's early false exit (xor al, al; pop ebp; add esp,
// 0x58; ret 8) sits in the middle of the body where ours lands after the main exit, and in the velocity block retail
// keeps the view pointer in eax and forms the facing pointer late where ours forms it in esi from the view call; the
// single-exit bool spelled as a direct return true and return false measures 508.
// MiniMax B (11-12): no new form, no lower score (382); the normalised instruction streams differ in two ways: the
// early false exit (xor al, al; pop ebp; add esp, 0x58; ret 8) sits at retail's 0x1aac35, in the middle of the
// body, while here it lands after the main exit at the end of the function, so every later branch target is
// displaced, and the velocity block colours its registers differently (retail keeps the view pointer in EAX and
// the zero vector in XMM4, ours in ESI and XMM3). Writing the rejection as an early return (the entry tests
// returning false at once, the body outside them, or the three tests as separate else branches) gives 508 or 527
// at a 0x54 frame, since the result byte is then folded away and the frame loses four bytes, so the shared exit
// with the result byte in its stack slot stays as it is. The permuter (run with the 0x25d740 and 0x25d690
// contexts, since retail inlines those two callees) finds no rewrite that matches retail, so the body stays.
// MiniMax E (11-11): no new form, no lower score (382): the frame and the length agree and the early false exit's place is right, but the object/magnitude and query scalar homes still differ, and the helper retail keeps out of line is expanded here (0x25d740, in another file): BLOCKED-BY 0x25d740.
// MiniMax S (11-11): no new form, no lower score (382): the frame and the length agree, but the early false exit's place, the object/magnitude homes and the query scalar homes still differ.
// MiniMax G (11-14): no new form, no lower score (382): an early `return false` for the three flags folds the result byte away (frame 0x54, 508); retail keeps the byte and puts its false exit at +0xe5.
// MiniMax H (11-14): no new form, no lower score (382): the frame and the length agree, but the early false exit's
// place, the object and magnitude homes and the query scalar homes still differ, and any early return form here
// folds the result byte away and shrinks the frame to 0x54, which reads 508.
// MiniMax C (11-14): no new form, no lower score (382): the frame and the length agree (1904 bytes against
// retail's 1904) and the early false exit's place is right, but the helper retail keeps out of line (0x25d740,
// in another file) is expanded here, so the object and magnitude homes and the query scalar homes still
// differ; an early exit for the three flags folds the result byte away and reads 508 at a 0x54 frame.
// MiniMax D (11-16): no new form, no lower score (382): the frame and the 1904-byte length agree and the early false
// exit's place is right, but retail keeps the view pointer in EAX and forms the facing pointer late with
// `lea esi, [eax + 0x2c]` where this build forms it in ESI from the view call, and the helper retail keeps out of line
// (0x25d740) is expanded here: BLOCKED-BY src/ai.cpp; the two early-exit forms fold the result byte away and read 508
// and 495, so the shared exit with the result byte in its stack slot stays as it is.
// MiniMax R (11-15): no new form, no lower score; the 79 differing hunks still come from the
// velocity block (retail keeps the view in EAX and forms the facing pointer late with `lea esi, [eax + 0x2c]`) and from
// 0x25d740 being expanded here where retail keeps it out of line, and that body is in src/ai.cpp: BLOCKED-BY that file.
// Earlier (382): the frame and the length agree, and the early false exit's place, the
// object/magnitude homes and the query scalar homes still differ (one earlier round found no new form).
// b2G walk (r719): every block, field offset, constant and call argument (including 0xfa1a0's 3 register + 11 stack arguments, whose
// first output is the reused speed local) checked against retail 0x1aab50-0x1ab2bd; no logic or precision difference found. The written-out
// object-speed root now uses length_sq3f (same code, 382); magnitude3d would be a call (481, 1887 bytes) where retail inlines the x87 body;
// dot3f sums i,j,k where retail sums k,j,i, so it is not used. What remains is allocation and scheduling only.
// Round 53 (lane 11, fast): value fix kept: the trajectory call's origin is the actor's position and its
// target the prop's position (retail passes the prop's point in EAX and the actor's in ECX, the registers the
// matched 0x2900b0 uses for target and origin) 384 -> 382. Tried: the entry flags through a forceinline
// predicate 519 (exit still last, frame 0x54, 0x25d740 inlined); the flag preset true and cleared in an `if`
// then tested 527; local_1/local_3/local_4 declared at the top 384 (same code); the computed flag declared
// before local_0 517; on the value fix: an object pointer for the velocity reads 411 (1919 bytes), the
// computed entry flag 517. Every form whose false exit is threaded (computed flag, false default) also moves
// arg_0 into EDI and drops the frame to 0x54.
// Earlier (384): Frame 0x58 and length agree; early rejection, object/magnitude and query scalar homes remain.
// Frame 0x58 and length agree; early rejection, object/magnitude and query scalar homes remain.
// Lane 6 r85: retail lays the early false exit (`xor al, al; pop ebp; add esp, 0x58; ret 8`) right after the
// `goto local_7` jump; ours puts it last. `bool local_2 = !f13 && !f14 && !f2d; if (local_2) {...} return
// local_2;` (and the same with an if/else setting the flag) lands it where retail does, but arg_0 then takes
// edi from the settings pointer and the frame drops to 0x54: 517. Inverted test with the false arm first 386
// (identical code); early `return false` then `bool local_2 = true;` 511; named admission bool 517.
// Earlier: frame 0x58 and length agree; early rejection and query scalar/object homes remain.
// Frame 0x58 and 1904-byte length agree; early rejection and query scalar homes remain.
// frame 0x58 and length agree; early rejection and query scalar/object homes remain.
// Earlier: Frame 0x58 and 1904-byte length agree; early rejection and query scalar homes remain.
// Earlier forms: prediction loop 482; initial velocity snapshot 538; direct
// early false exit, frame 0x54 versus 0x58 and scratch
// homes differ; prediction loop 482; initial velocity snapshot 538; direct
// eligibility 484; full-width readiness 495; fallback copy loops 541.
// j92: actor/settings registers agree; frame 0x54 versus 0x58, early false exit and speed/object homes remain; retain facing view and native planar copy.
// shared velocity length 486; separate minimum speed 488; retained facing vector 472; planar direction copy
// 476; direction length by arm 482; facing position view 471; facing prediction seconds 472; facing planar
// copy 466; facing direction length 473; planar speed homes 466; planar position view 464; planar position
// speed homes 464; planar position late 466.
// Previous form: Frame 0x54 versus 0x58, early false exit and speed/object/request homes remain.
// late object receiver 470; trajectory planar view 466; direct request view 466;
// test-derived readiness 410; conditional approach factor 466 (fast).
// Previous form: frame 0x54 versus 0x58, early rejection and query homes remain.
// Separate query in/out scalar 494; wider output scope 410; wider trajectory scope 410;
// scalar/output and scalar/trajectory scopes 494 each; output/trajectory scopes 410;
// all query homes 494; all homes with earlier query-scalar declaration 494.
// Target velocity view 487; object velocity view 386; both 384 (two-point increment rejected);
// byte readiness 410; target/object/both views with byte 487/386/384; native readiness 422.
// Direct six-use object velocity field producer 386 kept (plain), removing the one-use object pointer.
// Actor/target/both position receivers 443/451/461; both at receiver 441; actor at entry 463;
// positions with direct rejection 493, named query scalars 461, named query direction 461.
// Frame 0x54 versus 0x58, early false exit and speed/object/request homes remain.
// frame 0x54 versus 0x58, early rejection and query homes remain.
// query output names 410; native request clear 474; positive mode arms 483; far prediction first 413; request
// mode first 522; relative velocity expression 413; direct facing field 524; deadline mode first 510.
// Complete slot/target/both layouts 386/386/386; paired approach projections 386;
// slot/target/both layouts with projections 386/386/386; both layouts with early rejection 511.
// On the direct velocity producer: false-default result 497; completion-time success 511;
// byte/word results 431/447; early rejection 511; single-exit admission 497;
// completion-time byte/word results 505/510.
// Native distance/rate/both observations 470/495/487; complete actor-facing
// value alone/with distance/with rate/with both 516/575/565/586; complete
// observations plus paired query names 586. Opening 0x58 frame/body restored;
// early rejection and magnitude/object/query homes remain.
// Object velocity before magnitude / after weight / after normalization 384/445/465;
// initialized distinct query speed / flight output / both outputs 453/452/478;
// distinct speed or flight output with earlier object receiver 455/455. Two-count gain rejected.
// Native memcpy: full facing fallbacks 386; actor/constant query fallbacks
// 386/386; facing-test planar initializer 386; request planar publication 386;
// request fallbacks 386; queried planar publication 386; all copies 386.
// Native predicted point/shared difference 451; x/y/z order and aggregate point 447/447;
// point plus shared squared length 447; query output scope, scalar names, declaration
// order and their combination on the point graph 451/451/451/451. Original body restored.
// Entry/eligibility/final-approach/deadline Boolean reductions 506/493/407/440;
// all mode reductions 510; entry plus modes 477; early test-derived eligibility
// on the native velocity receiver 393; entry reduction plus that result 505.
// Round 177: Shared dot at alignment/backward prediction/both/approach/alignment+approach/
// backward+approach/all three, then all with opposite helper inputs: 386 each. Exact-only
// grouping forms restored; early rejection and magnitude/query homes remain.
// Existing squared-length helper 384; uniform projection products 480; both 460;
// all prediction products 386; helper/prediction 384; projection/prediction 480;
// all producers 460; all with target velocity receiver 456. Original restored.
// Round 341: One vector-length scalar before prediction, target receiver and direct-facing graphs 384/383/517/520; after prediction 386/384/513/514. Two/three-count gains dropped; original body restored.
// Round 354: complete shared relative-velocity difference 391; every-use object producer 509;
// both 484; native request initialization on the recovered frame 472; with shared difference 477;
// with every-use object producer 506; all three 430; all with wide eligibility 493. Original restored.
// Round 193: Existing metadata providers ordinary-inline singly, all pairs and all,
// then separate noinline declarations on all three: 386/386/386/386/386/386/386/386. Original restored.
// Round 227: Prediction/facing/query fallback vector setters, all subsets, then early distance default 382/466/467/484/485/491/492/494.
// Original body and all helpers restored.
// Round 392: Entry result from each individual flag and each flag pair, then the first pair in byte/long
// storage: 476/476/476/393/395/396/438/454. Complete original entry/result and body restored.
// Round 399: Magnitude/weight phase scope, readonly magnitude, magnitude/distance names and all
// combinations, then coefficient/time names: 384 each. Original restored.
// Round 206: Combined metadata/prop guard, query rejection else-if, typed request direction and all
// subsets [384, 384, 384, 384, 384, 384, 384]; all with returned admission predicate 517. Original restored.
// Round 220: Early distance-limit scope/exhaustive/conditional/complementary producers 398/402/402/402;
// the same four with the actual native slot formal and no cast alias 398/402/402/402. All retain
// retail length but regress; complete original body, formal, sole declaration and every query restored.
// Round 42: complete target/object velocity scalar values retained at all uses
// 513/502; complete prop-facing value 489; target/object, target/facing and
// object/facing value pairs 555/583/544; all scalar values 603; all native vector
// values 574. Original pointers, fresh reads, arithmetic, query aliases and body
// restored; frame 0x58, early rejection and magnitude/query homes remain.
// Lane 18 round 6: the first 66 instructions agree; retail's false exit after the `goto local_7` jump shifts
// positions by 3-5 to about index 430. Retail keeps the actor in ESI into the velocity block, forms the facing
// address late (`add eax, 0x2c`, later `lea esi, [eax+0x2c]`) and spills the AI object pointer (velocity read
// at +0x88). Then-arm `return local_2;` with a final `return false;` 510; false-initialised result without the
// else arm 496; object pointer local for the six velocity reads 409 (1918 bytes); facing field read at each use
// 513 (1941 bytes); both 524; `facing` declared in the else arm only, the then-arm copy read from the field
// 477 (1906 bytes). Original body restored.
// Round 37 (lane 1, fast): the existing magnitude3d call for the written-out object-speed root 482
// (1886 bytes: our LTCG keeps the call, retail inlines it here and calls it in 0x1aa0d0); result
// preset false without the else 496 (frame 0x54); no facing pointer, the prop view's facing read at
// each use (retail addresses it off the view) 513 (1941 bytes); that with an object pointer and
// `object->velocity` reads (retail spills the object pointer, not object + 0x88) 524; the object
// pointer alone 409.
// Round 181 (lane 3): aligned through the moved early exit only 170 rows differ: our code is
// retail's apart from the early false exit's place (retail puts it after the first `goto local_7`
// jump; ours is last) and the object/facing/query homes. Retail stores the true result once
// (`mov byte [esp+0x13], 1`) and reloads it at the end, so its result is not folded to a constant
// even though the false path has its own exit. The result preset true with the false arm first
// 399 (the true store hoists to the entry, the exit stays last); an early `return false` with the
// result declared true before it 510 (frame 0x54: the result folds); the facing pointer declared
// after the flag and vector 384 (identical); the near-facing flag set before its copy 384
// (identical); that copy read from the view directly 397.
// Lane 18 round 15 (fast with the callees): VC pulls a block up behind its first predecessor's chain only when jump
// threading created it, so retail's false exit is a threaded copy of the return; the computed entry flag
// (`bool local_2 = !f13 && !f14 && !f2d; if (local_2)`, lane 6's form) re-measured 517: it lands the exit where
// retail does, but arg_0 then keeps EDI (the settings pointer is spilled) and the frame is 0x54. On that form:
// `!(f13 || f14 || f2d)` 517; the actor taken before the flag 518 (1921 bytes); the settings lookup before the
// actor 511 (1912 bytes); a redundant `local_2 = true` in the then-arm (diagnostic) 530. On the original form:
// the last 0x1a9e00 dispatch moved after the if and guarded by `local_2 &&` 406 (the exit stays last); the
// result declared before the slot view 384 (identical).
// Round 262: Returned admission predicate with entry declarations of query speed/time/direction,
// their three pairs/all, and all plus actual request: 517 each (1926/1904, frame 0x54).
// Original result, scopes, input/output query aliases, arithmetic and complete body restored.
// Round 288: Prop handle before/after metadata, then before with actor/target/both position receivers and after with actor/target/both receivers,
// 458/473/500/494/477/457/494/483 (fast). Original complete body, observations, helpers and call roles restored.
// Round 232: Complete branch-owned direction distance 382; query scope/names/
// declaration order 382/382/382; target-velocity receiver and scope/names/both 381/381/381/381.
// Three-count best rejected; all executable code, query aliases and observations restored.
// Round 118 (fast): an object pointer local from the object getter 411 (1919 B), from the pool expression 411; the
// dot product through the view's field 400 (1908 B), with the object pointer 484 (1918 B); the weight as a ternary 386;
// the object velocity pointer before the magnitude 381 (one count, not kept).
// Round 318: Progressive returned admission at short-circuit boundaries, first/last/all flag
// partitions in bool/byte, then first/last in long; 517/517/517/526/526/526/543/543. Original
// whole body and helpers restored.
// Round 331: Query and later planar directions share one consumed vector at
// direction/eligible/entry/receiver scopes 392 each; with sequential query/deadline time storage 394
// each. Original workspaces, entry/result graph, query aliases and entire body restored; early
// rejection and magnitude/query homes remain.
// Round 536: True result published after actor/metadata/initial prop phase/before deadline, bool then byte storage: 384/389/419/526/431/436/466/500 fast.
// Original result, admission and complete body restored; early exit and magnitude/query homes remain.
// DL249: Coherent original-provider inline contracts, seven subsets, then all with an
// earlier uninitialized result declaration: 466/440/507/382/466/440/507/507.
// The isolated third contract ties; others lose matched callers. All declarations and bodies restored.
// AC486: Complemented rejection result owned at entry, bool/byte/word/long 528/528/545/544;
// branch-owned complement 437/437/448/453. Original result and whole body restored;
// early rejection placement and magnitude/query homes remain.
// N328: Readiness false producer at far entry versus only the non-action mode, bool/byte/short/long:
// 382/382/482/415/380/380/480/413. NOT kept: complete bool/byte results gain only two. Original
// readiness, admitted return and query aliases restored; early rejection and magnitude/query homes
// remain.
// N334: Paired query success across fallback, nested/flat/exhaustive/complete fallback arms
// in bool then byte storage: 461/461/382/461/461/461/382/461. Exhaustive forms tie; other frames move
// to 0x54 and 1908 bytes. Original query aliases, call roles, result and complete body restored.
// AC492: Complementary internal eligibility, test-produced bool/byte/short/long
// 389/389/450/452; branch-produced complement 383/383/449/451. Original admission,
// eligibility, query aliases and complete body restored; early rejection and magnitude/query homes remain.
// Y547: Active-unit state publication, split/exhaustive-success/conditional/exhaustive-failure,
// bool admitted result 398/470/384/470; byte result 445/500/429/500.
// Original field-result graph and complete body restored; early rejection and scalar homes remain.
// Round 33 (m3 lane 18, fast; 0x1a9d80 and 0x1a9e00 matched each time): the outer test inverted with
// the false arm first 382 (same code); one goto to the single return, result preset false 496; the
// game time read at its only use 441 (1907 bytes); the facing threshold as a 0.95 preset with an if
// 381 (one count, not kept), as a full if/else 382; the distance zeroed in the facing arm 382; the
// limit declared in the flag block 396, as a ternary there 400; the field_2e approach flag as an if /
// else-if chain 455 (1912 bytes). All restored; the threaded false exit's place remains.
// Round 35 (m3 lane 18, fast, 0x1a9d80/0x1a9e00 matched each time): the first goto replaced by nesting
// (the approach arm in the threshold test's else, `field_2c` set in both arms, no near flag) 492 (1888
// bytes); the near-limit comparison written `unknown28 < field_1c` 382; the timeout scale passed
// straight to the rounding helper 382; the near flag declared before the facing pointer 382; kept: the
// second goto (the near-limit stop) as an `else if` for the approach query 382 (plain, same code).
// Y558: Shared add-scaled/difference prediction into a point or consumed direction,
// squared-length boundary independently, 478/478/478/478; complete relative-velocity
// input on each graph 474/474/474/474. NOT kept: all regress and change the frame or
// length. Original prediction, helper set, query aliases and complete body restored.
// Round 57 (m3 lane 13, fast; 0x1a9d80/0x1a9e00 matched each time): the prop-index test inverted (`== NONE`
// clears field_2c first) 497; the inner admission test inverted with `local_6 = false` first 382 (same code);
// local_6 dropped with the second test re-testing field_12/17/18 442 (1907 bytes); the second goto as
// `local_10 = false;` 382 (same code); the query scalars renamed to sort in retail's slot order (local_20 <
// local_19 < local_15 by address: flight_time/launch_speed/prediction_time) 382 and in the reverse order
// (time_of_flight/rise_speed/lead_time) 382: names do not move these homes.
// AC513: One metadata near-limit observation, with readonly metadata/prop/both,
// returned admission, original-object receiver, query-output names or shared squared length:
// 469/469/469/469/519/478/469/471. NOT kept: retail reloads the limit; no exact
// match, frames/lengths move away. Original observations and whole body restored.
// P299: Input-only actor/metadata/paired prop receivers on the current velocity graph,
// seven subsets and immutable bindings: 382 each. Original complete body restored;
// early rejection island and magnitude/object/query homes remain.
// P301: Threaded admitted result plus native complete object-base receiver, acquired
// after magnitude/weight, each with retained/direct facing reads, bool then byte:
// 534/571/522/554/551/588/543/585. NOT kept: all regress and enlarge code; original
// result, velocity/facing receivers, query aliases and full body restored.
// DH322: Sequential magnitude/query speed, prediction/flight duration and limit/direction distance,
// seven subsets then entry declarations: 384/445/382/446/384/445/446/446. NOT kept:
// storage nonmatches; original scalar lifetimes/body restored, early exit and query homes remain.
// AC516: Complete post-query planar-facing admission, bool/byte/short/long at computation
// or with the direction-workspace declaration: 382/382/382/382/382/382/382/382.
// NOT kept: one-use predicate storage unmatched; original gate, query aliases and complete body restored.
// AC520: Planar normalizer returns at query-pair/facing/request-pair producers, subsets
// 1/2/4/3/5/6/7 then phase-owned uninitialized storage: 382/382/382/382/382/382/382/382.
// NOT kept: one-use call-result residence does not match; original calls, aliases and full body restored.
// AC523: Uniform magnitude-square/sum domains, native terms with real/double sum,
// real terms with native/real/double sum, double terms with native/real/double sum:
// 382/381/382/468/381/381/468/381. NOT kept: best gain one and arithmetic storage
// unmatched; original magnitude, query aliases and complete body restored.
// F367: Complete facing-alignment/prediction-seconds/projected-distance nodes, masks 1/2/4/3/5/6/7, then all with remaining-distance node: 382 each. NOT kept: eight byte-neutral trials; original arithmetic, live observations, query aliases and full body restored.
// AC525: Complete final dispatch eligibility/rejection results in bool/byte/short/long,
// eight at 382. NOT kept: predicate residence unmatched; original final guards,
// field observations, query aliases and full body restored; early rejection island remains.
// AC527: Shared two-mode timeout publication, positive/complementary bool/byte/short/long,
// 422/422/434/433/422/422/434/433. NOT kept: assigned-result residence unmatched and
// extent grows; original comparisons, publication paths, query aliases and whole body restored.
// AC531: Live unit-handle field references/pointers acquired at actor/metadata/prop/action
// boundaries, eight at 382/1904 bytes. NOT kept: native field identity canonicalizes;
// early rejection and magnitude/query homes remain. Original whole body restored.
// AC534: Request-submission accepted/rejected results in bool/byte/short/long,
// at the original call with the admitted return live: 382/382/382/382/382/382/382/382.
// NOT kept: one-use call-result ownership lacks equality; original dispatch, state stores,
// query aliases and whole body restored. Early rejection and magnitude/query homes remain.
// AC536: Complete initial near-stop stop/continuation result in bool/byte/short/long:
// 381/381/381/381/381/381/381/381. NOT kept: one-point gain below the gate and no equality;
// original near gate, provider timing, query aliases and full body restored. Early rejection island remains.
// F385: Existing vector-union component-array observations in target velocity, facing
// and working vectors, seven subsets, then actual position arrays: eight at 382.
// NOT kept: byte-neutral homes/exit diagnostic; original complete body and query aliases restored.
// AC560: Returned actor/state/view record references, seven subsets, then complete facing
// reference: 382/382/382/382/382/382/382/382. NOT kept: no byte equality; early rejection and magnitude/query
// homes remain. Original receivers, query aliases, arithmetic and full body restored.
// Round 90 (m3 lane 16, fast): the query vector and scalars declared in reverse order 382 (same code); the else arm as
// `return false;` 509; the result declared before the slot view 382 (same code); the prediction scale written rate first
// 382 (same code); the entry tests as `f13 || f14` and `else if (f2d)` false arms ahead of the body 382 (same code).
// Aligned by sequence, 160 rows differ: the false exit placed last shifts everything up to retail's place for it.
// m3 lane 8 r146 (fast; aligned/masked base 155/105): `local_2 = true` at the end of its block 508; `local_4 = NULL` declared before
// the actor pointer 494 (1913 bytes); `bool local_2 = true;` at its declaration 397; local_2 declared before local_0 382 (same code);
// local_6 computed directly from its three tests, no else arm 389.
// Lane 12 r107 (fast; masked aligned count in brackets, 105 at 382): retail reads `local_8->field_4.x` and the actor
// position's x through the two addresses it later passes to 0xfa1a0 (`lea ecx, [esi+0x238]; lea ebx, [edi+4]` ahead of the
// direction vector), y and z off the bases. Named actor/target position pointers for the direction vector and both 0xfa1a0
// calls 453 [104] (1906 B; every component then reads through them); the facing pointer formed after the first dot (that dot
// through the view's field) 494 [164] (1918 B), formed after the direction vector 509 [168] (1940 B); lane 6's computed
// entry flag with an object pointer for the velocity reads 533 [129] (1945 B); the 0.95 facing test through the existing
// dot_product2d 382 [103] (same score; retail's j-then-i product order is not restored).
// Round 68 (m3 lane 15, fast): the admission as an else-if chain setting the result false per flag 527 (1885 B); the
// result as `char` returned as `!= 0` 438 (1925 B); `bool local_2 = false;` with nested flag ifs 495; the else arm as
// `return false;` 508; the result declared before the state pointer 382 (same code).
// Round 169 (m3 lane 6, fast with the file's 15 matched functions and 0x1aa0d0 unless noted): the object-speed root
// through the existing magnitude3d, plain check, 481 (1887 bytes: still a call in the full build too); the facing-request
// helper shared with 0x1aa0d0 382 (same code); the prediction products written field first 382 (same code); the weight's
// dot read through the prop view (retail's `[eax + 0x34]`) 401 (1909 bytes); no facing pointer until after the prediction
// 516 (1944 bytes); the shared predicted-offset helper 444 (1906 bytes); the shared planar facing test 480 (1915 bytes).
// M3 lane 1 r90 (fast with the file's functions and 0x265d30; aligned/register-masked counts in brackets, control 382
// [155/82]): BLOCKED-BY 0x25d740's inlining. Lane 6's computed entry result (`bool local_2 = !f13 && !f14 && !f2d;
// if (local_2) {...} return local_2;`, re-measured 508 [239/121], 1921 B, frame 0x54) is retail's shape except that our
// link inlines 0x25d740 there (20 calls against retail's 21). Diagnostic, reverted at once: the same form with 0x25d740
// kept out of line (a noinline declaration in its own file) gives retail's frame 0x58, the false exit at retail's place
// (after the first `goto` jump), retail's 1904 bytes and the first difference at +0x147: 394 [151/88]. The call sits
// under three tests there, and one more test (diagnostic) also keeps it out of line, so the inliner goes by the call
// site's static frequency: the && test in the `if` (this body) keeps the site cold but leaves the false exit last, and
// the computed result threads the exit but warms the site. Retail never inlines 0x25d740 (24 callers), and matched
// 0x1b4560 needs `#pragma inline_depth(0)` around its call, so the getter's inline availability (its file's flags) is
// the question for a ruling. Forms: the computed result with the facing read off the view at each use and an AI object
// pointer for the velocity reads 577 [285/160] (frame 0x50; with 0x25d740 out of line 435 [207/118], 1956 B); with the
// object pointer only 533 [241/116] (with 0x25d740 out of line 416 [207/72], 1924 B, frame 0x54); with the f12/f18
// test as nested ifs 514 (still inlined); with the existing magnitude3d for the object-speed root 508 (same code: in this
// form our link inlines magnitude3d, as retail does, and 0x25d740 too); on this body `return local_2 != false;` 438
// [173/96] (1925 B, exit still last; the same numbers as round 68's char result).
// M3 lane 14 r80 (fast; masked = aligned count with registers masked, 111 at 382): register-blind, ours differs from retail in the
// early false exit's place and in the velocity block, where retail keeps the view pointer in EAX (facing read as [view+0x34], the
// facing pointer formed late with `lea esi, [eax+0x2c]`) and the actor in ESI, ours the facing pointer in ESI from the view call with
// the actor spilled. The first dot written facing first 382 (same code); `bool local_10 = 0.8f > unknown28` with the copy arm only
// 481 (masked 186); the distance local_17's zero declared at the top of the far arm 466 (112); the weight local_14's zero declared
// before the magnitude 382 (112); the 0.8 test negated with its arms swapped 468 (129). Re-measured: the facing field read through
// the view at each use, no pointer, 517 (1945 bytes, masked 154): it gives retail's view-in-EAX reads and late `lea` for the
// facing pointer, but local_8 and the actor swap ESI/EDI and the object velocity pointer is still formed (+0x88). On it, the
// object read through an `s_ai_object *` local (as this file's 0x1aa9f0, 0x1a9ec0 and 0x1aa750 do) 531 (1960 bytes, masked 152); that
// object pointer alone on the original body 486 (1924 bytes, masked 169).
// MiniMax I (11-16): no new form, no lower score (382): the rejection path still ends at a copy of the
// final exit at the end of the function instead of retail's own epilogue between the inner test's arms,
// so every later instruction pairs against the wrong one; the facing pointer is still formed by copying
// the view pointer into ESI instead of adding 0x2c to it, the actor handle is still re-read from the
// stack instead of the actor record, and the velocity block still multiplies different operands.
// MiniMax A (11-11, second pass): no new form, no lower score (382); the entry tests returning false straight away (the body outside them) makes our build fold the result byte away and shrink the frame to 0x54 (508), so retail's two exits - the false one at 0x1aac35 with its own epilogue and the true one reloading the result byte from the stack - are still not both there: ours ends the rejection path at the false exit at the end of the body instead of retail own epilogue, and in the velocity block ours still forms the facing pointer in ESI from the view call while retail keeps the view pointer in EAX, reads the facing field through it and forms the facing pointer late with lea esi, [eax+0x2c] with the actor in ESI.
// MiniMax I (11-17): no new form, no lower score (382): the rejection path still ends at a copy of the final exit
// at the end of the function instead of retail's own epilogue between the inner test's arms, and the helper retail
// keeps out of line is still expanded here; an early exit for the three flags folds the result byte away and reads 508.
// m3 lane 9 r136 (fast with 0x1a9ec0, 0x1aa0d0, 0x25d740, 0x25d690, 0x25d9b0, 0x1a9d80, 0x1a9e00, 0x1e4f90, 0x1e2030,
// 0x1f4280, 0xe6900, 0x30bf0, 0x2b400; control 382, aligned rows 155; body unchanged). Retail calls 0x25d740 here with no
// node test ahead of it (0x1aacb3: the two getters called one after the other) and reads the facing through the view
// pointer in EAX, forming a pointer to it only later (`lea esi, [eax + 0x2c]`); retail expands 0x25d740 in 36 functions and
// calls it from 24. The rejection written first (`if (f13 || f14 || f2d) local_2 = false; else { ... }`) 382 (same code);
// the result preset false with `return local_2;` at the rejection 508 (frame 0x54); the view getter guarded by the node
// (diagnostic: retail has no such test) 487 (frame 0x54); 0x25d740's body through the existing tracking_get 382 (same
// code here and in its other users); 0x25d740 as two ternaries 382 here but its users move (0x1ae820 111, 0x1b57f0 129,
// 0x1b7e40 91, restored); the facing read through the view at every use, no pointer local, 517 (1945 bytes); the pointer
// declared where retail first forms it, ahead of the facing test on the predicted offset, 516 (1944 bytes). Still
// BLOCKED-BY 0x25d740's expansion at this site.
// M3 lane 4 r218 (fast with 0x1a9d80/0x1a9e00/0x25d740/0x25d690, all matched; control 382): retail forms the two position
// addresses it passes to 0xfa1a0 ahead of the direction vector and reads x through them; a target-position pointer for the
// direction and both calls 458 (1910 B, frame 0x54), an actor-position pointer 448, an AI object pointer with the target
// pointer 487 (1927 B), with both pointers 460 (1929 B), both pointers declared at the top of the far arm 422 (1906 B).
// Body unchanged; the computed entry result still puts 0x25d740 under three tests, where our link expands it.
// M3 lane 13 r123 (fast with 0x25d740, 0x25d690, 0x1a9d80, 0x1a9e00, all MATCH; control 382, aligned 155, masked 86; the
// call count shows whether 0x25d740 stays a call, 21 = retail's). Entry forms that thread the false exit: the computed
// result 508 (20 calls, 1921 B, re-measured); the result preset true and cleared by the three flags, then `if (local_2)`, 522
// (20 calls, 1904 B), with magnitude3d for the object-speed root 522 (same code); the flag set in an if/else ahead of
// `if (local_2)` 508 (20 calls); `bool local_2 = false;` with the three-flag chain as the condition and `local_2 = true;` in
// the body 495 (21 calls, 1904 B, but the result folds into AL from the entry, frame 0x54, arg_0 in EDI), the chain as nested
// ifs 495 (same code); the computed result with the first goto replaced by nesting (field_2c set in both arms, no near flag)
// 487 (20 calls, 1913 B); `if (f13 || f14 || f2d) return false;` ahead of `bool local_2 = true;` 508 (21 calls, 1904 B,
// masked 98, frame 0x54: the result byte folds away). 0x25d740's body written through the existing tracking_get with
// `&tracking->view` (0x25d740 still matches): on this body 382 (21 calls, same code), with the computed result 508 (20 calls).
// Reading: retail keeps a constant true in the result byte, so its false path merged into the return in the IL and was
// cloned late (the threaded form), and the merge needs the computed test that warms this call site; matched 0x1b4560 needs
// an inline-depth pragma for the same getter at a warm site, so our link expands 0x25d740 more readily than retail's did.
// Still BLOCKED-BY 0x25d740's inlining. Body unchanged.
// M3 lane 14 r124 (fast with 0x25d740, 0x25d690, 0x25d700; calls counted in our column, retail 21): what decides the
// expansion of 0x25d740 at this site. Lane 6's computed entry result (`bool local_2 = !f13 && !f14 && !f2d; if (local_2)
// {...} return local_2;`) re-measured 508 (1921 B, 20 calls). With it, 0x25d740's body written so that it compiles to 39
// or 41 bytes keeps the call out of line and gives retail's frame, false-exit place and 1904 B, first difference +0x147:
// early returns 396 (0x25d740 14), the two ternaries 396 (0x25d740 18), `base` set by a first if and tested by an
// if/else 396 (14), nested if/else arms assigning NULL 396 (14). Bodies that compile to retail's 37 bytes are expanded:
// through the existing tracking_get 508, with named locals for every step 508. So our link's choice follows the getter's
// compiled size, and retail's 37-byte copy stays out of line at this site, so the difference is on the caller's side
// (the site's weight), not in the getter. Body unchanged; still BLOCKED-BY 0x25d740's expansion.
// M3 lane 13 r129 (fast with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all matched; control 382): the game time read
// inside the timeout arm that uses it 447 (1912 B); the near-stop timeout compare as `0.5f < ...`, the speed magnitude
// test as `0.0f < local_12`, the alignment test as `dot < local_26`, the planar length test as `0.0f < normalize2d(...)`
// 382 each (same code). All restored.
// M3 lane 12 r162 (fast; control 382; the call count shows whether 0x25d740 stays a call, retail 21): the getter through the
// existing inline prop_node_view on this body 382 (same code), on the computed entry result 508 (20 calls); the computed
// result with the eight getter copies in its own file turned into real 0x25d740 calls (those eight still match) 508 (20
// calls); the result preset false with `local_2 = true` at the end of the body 431 (1904 B, frame 0x54, the false exit at
// the entry); this body with `local_2 = true` at the end of the body 508 (frame 0x54, the false exit last); the computed
// result as `f13 || f14 || f2d ? false : true` 508 (20 calls). Diagnostics on the computed result (reverted): four calls
// on a dead path ahead of the site (caller growth) 508, still expanded; two dead extra tests around the getter call 485
// (21 calls, it stays a call). So our link's expansion follows the site's branch depth, not the caller's size: retail's
// threaded false exit with the getter out of line needs a site about two branch levels colder than the computed form gives.
// M3 lane 14 r132 (H2M_FAST with 0x25d740, MATCH each run; control 382): the computed entry result with the facing read
// off the view at every use 560 (1961 B), written `!(f13 || f14 || f2d)` 508 (1921 B), that with no facing pointer 560.
// Diagnostics with 0x25d740 kept out of line (reverted): computed result 394 (1904 B, retail's frame and false-exit place);
// with no facing pointer 433 (1938 B: the near arm becomes retail's `add eax, 0x2c` copy and the view stays in EAX, but the
// prop state and the actor swap ESI/EDI); the pointer formed after the predicted offset 432; main's body with no facing
// pointer 517; an AI object pointer for the velocity reads 435 / 416 (lane 1 r90's numbers). Still BLOCKED-BY 0x25d740's
// expansion at this site.
// M3 lane 12 r171 (H2M fast; control 382, aligned 155, register-masked 105): the reject path as `local_2 = false;` and a
// goto to the function's single return, the body unnested, 382 (same code: the false block's cloned return still lands
// at the end, 21 calls); the facing vector bound as `vector3f const &` to the view's field 382, the object velocity bound
// as `vector3f const &` 382 (same code each); the near arm's flag set ahead of the facing copy 382 (aligned 159); the
// facing pointer formed straight from the 0x25d740 call with no view local 381 (aligned 151, masked 108: the first dot
// then loads the state's field first, retail's operand order; a gain of 1, not kept); that with the velocity read
// through an AI object pointer at each use 486 (1924 B, masked 98). Body unchanged.
// M3 lane 15 r137 (H2M_FAST with 0x25d740, MATCH each run; control 382, aligned exact/stack-masked/register-masked
// 242/109/58; retail's false exit sits after the first goto arm, and its near arm forms the facing address from the view
// in EAX while the far arm reads the first dot off the view and forms the pointer later): the speed through the existing
// magnitude3d 468 (1904 B, 287/144/82); the facing pointer declared at the top of the far arm with the near arm copying
// the view's field 479 (1907 B), with magnitude3d too 493 (1927 B); the first dot written facing-first 382 (same code);
// the first dot through the existing dot3f, either argument order, 381 (1904 B, 240/107/57; a gain of 1, not kept).
// Still BLOCKED-BY 0x25d740's expansion at this site. Body unchanged.
// M3 lane 3 r302 (H2M_FAST with 0x25d740, MATCH each run; control 382 at 1904 B, aligned exact/register-masked 155/112,
// 21 calls): re-measured the facing pointer straight from the 0x25d740 call (no view local) 381 (aligned 151/112) and
// lane 6's computed entry result with it 508 (1921 B, 20 calls: 0x25d740 expanded). New: the prop pointer declared
// ahead of the two lookups 494 (1913 B); the near arm's flag set ahead of its facing copy 382 (aligned 159), with the
// facing pointer from the call 381; the near arm copying `local_9->unknown2c` (the far arm keeping the pointer) 397
// (1905 B); 0x1aa0d0's kept r125 form here (`local_17` declared bare and zeroed in the branch that copies the facing)
// 467 (aligned 156/115), with the facing pointer from the call 466. Reading of the aligned diff: beyond the false exit's
// place, retail reads the object velocity off the AI object pointer kept at [esp+0x20] (+0x88/+0x8c/+0x90) where ours
// keeps a velocity pointer in EBX, and forms the two position pointers for 0xfa1a0 ahead of the direction rows. Still
// BLOCKED-BY 0x25d740's expansion at this site. Body unchanged.
// M3 lane 15 r142 (H2M_FAST with 0x25d740, MATCH each run; control 382, aligned exact/stack/register-masked 157/109/58;
// the score is positional, so nothing below the threaded false exit can move it): the computed entry result tested as
// `if (local_2 == true)` 508 (1921 B, 0x25d740 expanded); the computed result then `if (!local_2) return false;` with
// the body unnested 526 (1911 B, frame 0x54, 0x25d740 expanded), `return local_2;` there 526; diagnostics, not keepable
// (an always-true test in front of the getter site): `else if (!field_18 && local_1)` on the computed result 489
// (1904 B, 0x25d740 a call, object-speed root a call), with `&& local_0` too 490. Re-measured: result preset false 495,
// rejection written first 382, computed result 508, that with magnitude3d 508 (both expanded), magnitude3d alone 468.
// Checked prop index or missing arm first 382/496; assign the prop in every
// branch or handle no metadata first 415/415; checked index with read-only metadata
// 382. Usable prop index selected first, missing index arm first, or exhaustive pointer
// assignment from the selected index 382/496/473. NOT kept: the tying forms still send rejection to the late exit.
// M3 lane 3 r307 (H2M_FAST with 0x25d740, MATCH each run; control 382 at 1904 B, aligned 155 by a sequence diff): the
// facing read off the view at every use with no pointer 517 (1945 B, aligned 218); the velocity through an AI object
// pointer at each use 486 (1924 B, aligned 223); both 531 (1960 B, aligned 219), all re-measures of listed forms on
// this base with the aligned count added: none is closer structurally either. The exits respelled on the nested body:
// the rejection as `return false;` with the result returned after the body 508; `return true;` at the end of the body
// and `return false;` after it 508; `return local_2;` at the end of the body and `return false;` after it 508 (each
// 1904 B with 0x25d740 expanded, the listed 508 code). Still BLOCKED-BY 0x25d740's expansion at this site.
// M3 lane 15 r146 (H2M_FAST with 0x25d740, MATCH each run; control 382 at 1904 B, 21 calls). Ours is retail's
// instruction for instruction up to the first goto arm's jump; retail then places the false exit (`xor al, al`, its
// own epilogue) there and ours places it last, so every later row is four off. Forms: the entry test as `!(f13 || f14
// || f2d)` 382, the far-limit flag declared ahead of the limit 382, the result declared ahead of the slot pointer 382
// (same code each); `local_2 = true` after the two lookups 389; the prop pointer declared ahead of the tag lookup 496
// (1913 B). Still BLOCKED-BY 0x25d740's expansion at this site.
// M3 lane 5 r252 (H2M_FAST with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382 at 1904 B): the
// timeout's frame count computed inside its real_to_long call (no float local) 382 (same code); the near flag declared
// bare and cleared at the top of the far arm 383; the object velocity pointer declared just ahead of the facing test
// that first uses it 446 (1908 B); the result declared ahead of the slot pointer 382 and the near-limit flag ahead of
// the limit 382 (same code each). Body unchanged; the false exit still lands last (first difference +0xf, its jump).
// M3 lane 15 r154 (H2M_FAST with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382 at 1904 B): the
// computed entry result puts the 0x25d740 site under three tests (the result, the else of the field_12 test, the
// field_18 test), where this build's link expands the getter and retail's calls it, so the threaded false exit and the
// call do not come together here (BLOCKED-BY the link's inlining limit, not a source form). Forms on this body: the
// three direction rows written i, j, k 382; the alignment dot written i first 382; the first dot written i first 382
// (same code each); the first dot named before its divide 381, with the 1 added after the quotient 381 (a gain of 1,
// not kept); the actor lookup ahead of the entry tests 489 (1909 B). Body unchanged.
// Planning before the active-unit test 500, snapshot of active state 455, three-way motion
// selection 516, pending or active state before planning 500. Returning the admission predicate
// gives 525/514/525/525. The entry rejection still needs the early false return and the
// planning block's two out-of-line prop lookups together.
// M3 lane 12 r210 (H2M_FAST with 0x25d740, MATCH each run; control 382 at 1904 B, aligned exact/stack/register-masked
// 127/109/58): main keeps 0x25d740 a call at the 3-test sites of 0x1b4560, 0x1b4680, 0x1b7b90 and 0x261510 with
// `#pragma inline_depth(0)` around it; as this function's one compiler-setting diagnostic (not kept), that pragma under
// the computed entry result gives 394 at 1904 B with the false exit in retail's place (first difference +0x147, aligned
// 129/107/61); the pragma alone on this body 382 (same code). Source forms on that diagnostic base: no facing pointer,
// the view's field read at each use, 433 (1938 B; the near arm and the first dot become retail's, but the prop state
// takes ESI and the actor EDI from the entry); the pointer formed ahead of the second dot 426 (1933 B); at the top of the
// far arm 479 (1914 B); straight from the getter call with no view local 392 (aligned 124/102/56, the closest); each of
// these four with an AI object pointer for the velocity reads 416/435/415/429. The allocator ranks the prop state (152)
// above a late facing pointer (99), so the state takes ESI; a pointer formed at the call ranks first (156) and holds ESI
// across the far arm, where retail keeps the actor in ESI and the view in EAX. A forced-ranking search on the 392 form
// finds no single decision better than 384, so several are still needed. The three call setups at the end (0x1a9d80,
// 0x1f4280, 0x1a9e00) use scratch registers one step behind retail's eax/ecx/edx rotation in every form. Body unchanged;
// still BLOCKED-BY 0x25d740's expansion at this site (or the ruling on the pragma).
// M3 lane 7 r252 (fast with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382, masked aligned 84):
// the result preset true, the entry test clearing it and jumping to the single return with the body after it 397 (the
// true store hoists above the entry tests and the exit stays last); that with the result declared first 397; the result
// preset false and set by the entry test, then `if (result)` around the body 529 (1914 B, frame 0x54); the result
// preset false with no else arm 495 (frame 0x54: the result keeps its byte and reload, but false is loaded into al
// ahead of the tests and the exit is shared), declared first 495. Body unchanged.
// M3 lane 13 r182 (fast with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382, 21 calls as retail).
// Re-measured on today's tree: the entry rejection as an early `return false;` with the body un-nested 508 keeps 0x25d740
// out of line (21 calls, the same call set as this body), but the result then folds to a constant (frame 0x54, no byte
// home) and the cloned false return is still laid out last, so the exit's place does not follow the return's place in
// the source. Retail keeps the result in its byte home (stored 1 at the body's top, read at the end) with a separate
// `xor al, al` return after the first goto arm's jump. Forms: the rejection held in a named bool and returned early 526
// (1911 B); the prop block's goto replaced by a flag guarding the field_2c tail 468; the result initialised true at its
// declaration with the else arm kept 397 (first +0xd); the actor declared ahead of the entry test and assigned in the body
// 382 (same code); the result preset false and returned early 508. Still the false exit's place.
// M3 lane 3 r339 (fast with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382). Retail's false exit is
// the early-return copy of the epilogue (only EBP pushed yet) laid out right after the first `goto local_7` jump.
// Forms: the alignment weight as a conditional expression 384; the speed count rounded without the product local 382
// (same code); the last call's tests in the first call's order 385; the field_13 store as an if/else of true and
// false 469; the 0.8 test as `local_4->unknown28 < 0.8f` 382 (same code). Body unchanged.
// M3 lane 11 r199 (fast screens with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382 at 1904 B): lane 6's
// computed entry result re-measured 508 (1921 B, 0x25d740 expanded). New: the rejection as three `else if` arms each
// clearing the result, the body in the last else, 527 (1885 B); the true store moved to the end of the then-arm (else arm
// kept) 508 (the result folds); nested ifs for the three entry tests with the result preset false 495; the result preset
// false and set true at the end of the then-arm 431; the object velocity bound by a const reference instead of a
// pointer 382 (same code). Still BLOCKED-BY 0x25d740's expansion under the computed result. Body unchanged.
// M3 lane 4 r298 (h2m fast with 0x25d740 (MATCH); control 382). On the computed entry result (508, 20 calls): the
// field_12/field_18 chain as nested ifs with field_12's arm last 514 (1922 B); the null-settings and no-prop paths as
// early `goto local_7`s 511 (1904 B, 20 calls, frame 0x54); an AI object pointer for the velocity terms 533 (1945 B); a
// diagnostic extra `&& local_4` on the field_18 arm keeps the getter a call (21 calls, 475, frame 0x54), one branch
// level colder, as lane 12 r162 found. On this body: that AI object pointer 486 (1924 B). Aligned rows: retail also
// keeps the actor in ESI across the far arm and forms the actor-position and field_4 addresses early (their x read
// through them), where ours reloads the actor from the stack. Body unchanged.
// M3 lane 5 r286 (H2M_FAST with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH; control 382, aligned exact/
// register-masked 155/83). Retail reading: in the far arm both flag assignments end in one shared `jbe join; mov byte
// [esp+0x70], 1` tail (the first arm jumps into the second's), no false store, so the flag is set true under a test
// there; the join reloads the actor into ESI and the near arm jumps past that reload (it still holds the actor). Forms:
// the field_2e arm as `if (...) local_10 = true;` 382 (same code); both far-arm assignments that way 471 (retail's shared
// tail, aligned 165), with the near flag set ahead of its copy 471; that with no facing pointer (the view's field read at
// each use) 475 at 1904 B (masked 77, but the actor and the slot-data pointer swap ESI/EDI); that on lane 6's computed
// entry result 493 (1911 B, the getter expanded). Still BLOCKED-BY 0x25d740's expansion under the computed result.
// M3 lane 14 r198 (H2M_FAST with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH each run; control 382, aligned
// exact/register-masked 155/83; body unchanged). New entry lead without a pragma: lane 6's computed entry result with the
// body under `if (local_2 && !local_0->field_2d)` (the same with `&& !local_0->field_13`) 394 at 1904 B, first difference
// +0x147 (aligned 151/89): the repeated flag test leaves no code but puts the getter site one test deeper, so 0x25d740
// stays a call (21 calls) and the false exit, the 0x58 frame and the first 113 instructions are retail's; it is the same
// code as the inline-depth diagnostic of lane 12 r210. The whole three-flag chain repeated in that `if` 536 (1918 B, the
// getter expanded again). A repeated test is match-only, so nothing is kept. Forms on that 394 base (score, bytes,
// aligned exact/masked): no facing pointer 433 (1938 B, 207/126); an AI object pointer for the velocity reads 416 (1924 B,
// 207/73); both 435 (1956 B); the facing pointer declared ahead of the second dot, the near arm and the weight reading the
// view's field 432 (1937 B), with the object pointer 434 (1955 B); no facing pointer, object pointer and two position
// pointers for the direction rows and both 0xfa1a0 calls 450 (1959 B).
// With both far-arm flag assignments written `if (...) local_10 = true;` (retail's shared `jbe; mov byte, 1` tail) on
// that base: main's facing and velocity pointers 409 (1886 B, 143/80), with the two position pointers 307 (1904 B, 151/92);
// velocity pointer and no facing pointer 330 (1888 B, 145/61), with the position pointers 407 (1904 B); velocity pointer
// and the late facing pointer 331 (1887 B, 145/60), with the position pointers 408; object pointer with main's facing
// pointer 367 (1911 B, first +0x2), with the position pointers 379 (1912 B); object pointer and no facing pointer 301
// (1906 B, 145/53), with the position pointers 279 (1909 B, 154/62); object pointer and the late facing pointer 300 (1905
// B, 147/51), with the position pointers 259 (1908 B, 154/58). The facing pointer declared bare and assigned at the top of
// each arm 438 (1914 B), with the position pointers 431; assigned in the near arm and ahead of the second dot 309 (1906
// B, 151/55); declared at the top of the far arm 437 (1913 B); the late pointer with the dot's k term written off the
// view 300 (same code as the late pointer: the address is rebased on the pointer once it exists). Second dot spellings
// with no facing pointer and the object pointer: i, j, k 301; `k + (j + i)` 302 (masked 77); j, k, i 301; `(k + i) + j` 301;
// dot3f(facing, direction) 375 at 1904 B (152/58); dot3f(direction, facing) 300 (1905 B, 147/51); each product written
// direction first 301. The facing pointer straight from the getter call (no view local) with the object pointer 370
// (1912 B, first +0x2), with the position pointers 383 (1913 B), with the velocity pointer 409 (1886 B), with the velocity
// pointer and the position pointers 305 (1904 B, 150/81), with the object pointer and main's flag assignments 415 (1925 B).
// Allocator reading on the closest forms (object pointer, no or late facing pointer): local_8 is the top-ranked integer
// candidate (152) and takes ESI with ESI and EDI both free; the late facing pointer ranks 99 and the actor's entry piece
// 102, so the actor gets EDI and local_3 ESI from the entry (first difference +0x37). A forced-ranking search of 42 single
// decisions finds one that matters: local_8 in EDI gives 170 with the first difference at +0x146. Left with it: the
// weight dot's operand order (retail loads local_8's field first), `local_15 * rate` (retail multiplies in place into the
// converted count), the order of the three direction rows and the 4-byte homes (retail: magnitude and actor-position
// pointer +0x1c, object pointer and local_20 +0x20, local_19 +0x24, local_15 with local_25 +0x28). Retail keeps the actor in
// ESI through the direction rows, forms both position addresses just ahead of the x row (x read through them), reads
// the second dot's k term off the view and forms the facing address after it (`lea esi, [eax + 0x2c]`) for the j and i
// terms and the two copies; its object pointer is spilled as the object, not as object + 0x88.
// LEAD (match-only, held as a patch): the computed result with the repeated field_2d test, the near arm and the weight
// reading the view's field, the facing pointer declared ahead of the second dot, the object pointer, both position
// pointers and both flag assignments as tests: 259 at 1908 B. Next: what keeps local_8 out of ESI (a higher-ranked value
// in ESI over the far arm, or local_8 live across the 0xfa1a0 call, which takes ESI).
// M3 lane 6 r287 (fast screen with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH each run; control 382 at
// 1904 B, aligned unmatched rows 155, register-masked 83). Forms: one, two or three earlier mentions of the lookup
// tables at the top of the body (diagnostic for the globals' numbering) 382 each (same code: the tick rate is not a
// member-0 read, so the mention order does not move the `count * rate` operand sides); the 0.95 angle test's dot
// written i term first 382 (aligned 153, masked 82: retail's operand sides for that dot, every row behind the exit
// still four off; not kept); the first prediction's time from the count conversion itself with the speed local
// assigned beside it 382 (same code); both 382 (the dot's code).
// Diagnostics, reverted: this file at /Ob1, on this body and on lane 6's computed entry result, keeps all 17
// functions of the file as they are and gives 382 and 508 (1921 B): the getter 0x25d740 is still expanded, so
// whether it can be expanded follows its own file. The getter's file at /Ob1 (its 46 functions and their 125
// outside callers screened, control 163 of 171 MATCH) loses 25 matched callers and gains none, so that file is not
// /Ob1 in retail and no flag gives this site: the getter is an ordinary candidate and retail's site is one level
// colder than three tests. On the computed result, two or six dead inline actor lookups or six dead dot3f
// expansions ahead of the getter site 508 each (same code): earlier expansions do not use up anything the getter's
// expansion needs. Reading: the fourth level has to be a test in the source that leaves no code, between the result
// test and the getter. Body unchanged.
// M3 lane 6 r289 (fast screen with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH each run; control 382 at
// 1904 B). The listing agrees row for row up to the rejection's exit block, which retail places after the first
// `goto`'s jump and ours after the main exit (every row behind it is shifted 8 bytes). Forms: the near arm's facing
// copy read through the view 397 (1905 B); the facing pointer declared after the arm flag and the copy vector 382 (same
// code); the velocity length through magnitude3d 468; the prop block written without the goto and the arm flag (the
// rejected test's store in an else arm, the state test nested in the other) 491; the speed conversion read for the
// prediction before the speed local is set 382. Body unchanged.
// M3 lane GC r7 (34 compiled fast trials with 0x25d740, 0x25d690, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1ab2c0 and
// 0x1ab300, all MATCH each run; control 382 at 1904/1904 B, aligned 127, masked 58; body unchanged): calling the existing
// shared helpers `point_offset_along_vector` + `vector3d_from_points3d` for the far-arm prediction with `dot3f` for the
// alignment weight, direction sign test and second velocity dot, `s_ai_object *object` for the velocity reads, no early
// facing pointer, `if (...) local_10 = true;` for both far-arm flag updates, i-first velocity/angle dots and `local_20`
// declared ahead of `local_19` automatically puts the actor in ESI and `local_8` in EDI across the full function without
// forced ranking: on main's entry 450 at 1904/1904 B (21 calls, frame 0x58, aligned 52, masked 25; without `local_20`
// swap 450, al 54/mk 27; without `dot3f` 453, al 69/mk 34; helpers alone on main 478); on the match-only repeated
// `field_2d` entry (held as a patch) 345 at 1904/1904 B, first difference +0x147 (aligned 48, masked 21, with `k,j,i`
// late position pointers 294 at +0x37). Zero-redundancy entry splits (2+1, 1+2, nested 2+1, 1+1+1, early `return false`)
// keep 0x25d740 a call (21 calls) alone 476..503; 1+2 split with late position/facing/object pointers and `if` flag updates
// scores 321 (317 with `dot3f` and i-first dots, aligned 78, masked 36: not kept, adds `sete` + byte store at +0x9 to
// shift alignment); computed `bool local_2` without `else` on the helpers body still expands 0x25d740 (493, 20 calls).
// Body unchanged at 382.
// M3 lane 12 r233 (fast with 0x25d740, 0x25d690, 0x1a9d80 and 0x1a9e00, all MATCH each run; control 382 at 1904 B;
// body unchanged): lane GC r7's repeated `field_2d` entry with the shared helpers, held as a patch, rebuilds at 345
// (1904 B, first difference +0x147, masked 21). On it: the far arm's prediction rows written directly on the fields
// (retail's `[esi+0x240]`/`[edi+0xc]` rows) 298 at +0x37 (aligned 122, masked 30: `local_8` now ranks 152 over the
// slot pointer's 140 and takes ESI from entry); `local_15` declared first in the far arm 376 (masked 31); the direct
// rows with a late facing pointer 371 (masked 33); the velocity dot in k, j, i order 342 (1906 B, +0x147, masked 22;
// the same code with or without the direct rows). Dead-local symbol counts 0..31 on the patch repeat every 8 states,
// none under masked 21 (the 110 state is masked 28); 1..15 on the direct-row form give masked 26..33. On main: the
// rejection as an early `return false` 508; a computed entry flag 508 (1921 B, the false exit placed as retail's but
// 0x25d740 expanded); the flag preset true, cleared, then tested 522 (frame 0x50). Body unchanged at 382.
// M3 lane GD r12 (116 fast trials + plain & full checks; 382 -> 23 kept at 1904/1904 B, 522/522 insns, +0x1d7,
// frame 0x58, 21/21 calls, masked 0, all 15 matched peers in file + 0x25d690/0x25d740 MATCH): clean entry
// `if (local_0->field_13) local_2 = false; else { local_2 = !local_0->field_14 && !local_0->field_2d; if (local_2) { ... } }`
// solves both 0x1aac35 false-exit placement and out-of-line 0x25d740 with zero redundant tests; paired with existing
// helpers (`point_offset_along_vector`, `vector3d_from_points3d`, `dot3f`), `s_ai_object *object`, no early facing
// pointer, `if (...) local_10 = true;`, separate `real minimum_speed;` for `function_fa1a0` output (fixing ticks reuse),
// `real local_17;` initialized in the `0.0f > dot3f(...)` arm, `dot3f(&local_11, &object->velocity)`, natural i*x+j*y
// 2D dot, and `long local_15 = local_0->field_30;` with `(real)local_15 * g_510c54->rate * local_14` passed directly.
// Progression: entry+helpers 345 (al 61, mk 31); + `vector3d_from_points3d`/`dot3f` rel_vel 347 (al 55, mk 27);
// + separate `minimum_speed` & arm `local_17` 351 (al 43, mk 19); + `dot3f(&local_11, &object->velocity)` 87 (mk 19)
// and inline scale 365 (mk 7); + `short local_15` 51 (mk 2); + `long local_15` 23 (mk 0). Left: +0x1c/+0x20/+0x24
// cyclic stack-slot permutation (`&position`/`local_12`/`object`/`local_19`/`local_20`, 14 lines; tried decl/scope/name
// orders, `vector3f_add_scaled` 23, `magnitude3d` 488 [22 calls], `direct_ijk` 70, `into_l11` 72, `init_direct` 279,
// `two_ifs` 25, `actor_pos` ptr 358) and 9 scratch-register lines (`ecx/eax/edx` vs `edx/ecx/eax`) at the final 3 calls
// (`tail_flip`/`tail_mul_swap` 23, `inline_l32` 72, `l30_inside` 41).
// M3 lane 7 r276 (fast screens with 0x25d740, 0x25d690 and six matched peers; body unchanged at 23): the first
// `function_fa1a0` call's input speed as its own `real speed = local_3->field_28;` (`local_19` left as the vertical-speed
// output only) clears the +0x1c/+0x20/+0x24 slot permutation: 13; with `local_31` folded into `real_to_long(...)` 11
// (folding `local_26` instead also 11; the fold alone on main 70). A one-use field copy, so not kept without a match.
// The 11 left on it: the ecx/edx reload pair after the position copy and the scratch registers of the last three calls
// (edx/ecx/eax wanted). Both come from the entry's `local_0->field_2d` read: its address is shared with the tail's
// `&local_0->field_2d` argument, which then does not advance the scratch rotation. An entry test on another flag (a
// diagnostic, not the same meaning) gives 1, only the entry offset differing. Not moved by: the tail address through
// `arg_1` 11; the entry test in an inline helper 11; the tail if/else swapped 11; the entry test through `arg_1` with the
// typed pointer declared inside 11; one combined entry flag 495. The final `field_2d` read takes no part (11 with it
// changed). Next: an entry form whose `field_2d` read does not share the tail argument's address.
// M3 lane 16 r240 (50 fast screens, 0x1a9d80 and 0x1aa0d0 listed for the callee trial; body unchanged at 23). Reading
// of the shared address, from an allocator diagnostic on the 11 form: the optimizer makes one address temporary for
// `local_0 + 0x2d`, defined in the entry block that reads `field_2d` and used again by the tail argument and the final
// read; at the tail it is rebuilt into EAX without advancing the scratch rotation, so `&field_2c` takes EAX again and
// `field_1c` ECX (retail: EAX, ECX, EDX, then EAX for the 0x1f4280 argument and ECX for the final byte). The temporary
// appears only when an explicit address is dominated by an earlier read of the same address: with the tail passing
// another flag's address (a diagnostic) there is none and the count is 1. A forced-ranking search over that
// temporary's allocator decisions found nothing better than 11, so the sharing has to go at the source. On the 11 form
// unless said (1904 B unless said): tail `&local_0->field_2c + 1` 11; entry `(&local_0->field_2c)[1]` 11; entry
// `!(field_14 || field_2d)` 11; `if (field_14 || field_2d) local_2 = false; else local_2 = true;` 11; tail through
// `(s_1aa0d0 *)arg_1` 11; tail cast through a byte pointer 11; entry read as a `const byte` through its address 11;
// the result test as `local_2 != false` 11, through a cast of its own address 11, through a const reference 13; a
// positive inline predicate for the entry 11; entry or tail through an inline one-past function 11 each; a forced
// inline wrapper for the tail call 11 (a plain inline one stays a call, 37); 0x1a9d80 taking two references (0x1a9d80
// still MATCH, 0x1aa0d0 unchanged) 11; one pointer local for either tail argument 13; a pointer local for `field_2d`
// declared at the body's top or at the entry 13; an entry const reference 13; the entry through an indexed pointer
// local to `field_2c` 13; the parameter read through its own address for everything 13, for the body 13, for the entry
// only 333; two pointer locals at the tail 333. One pointer local at the tail with the second argument written as that
// pointer plus one removes the sharing and gives retail's registers everywhere, 6 (four rows around a `lea ecx, [eax +
// 1]` and one product's operand order in the velocity dot): held as a patch on the 11 form. Entry shapes that move the
// false exit or the result byte: the flags split two and one with `local_2 = !field_2d` 510 (1908 B); a ternary 510; a
// three-deep chain with `local_2 = true` in the last arm 152; `field_13` then `if (field_14 || field_2d)` false, else
// true and the body 457; two computed bools 519 (1909 B); `local_2` preset false then `if (!field_14 && !field_2d)`
// 507 (nested 507); `local_2 = !field_14; if (local_2 && !field_2d)` 508; a chain assigning and then testing `local_2`
// 121; preset true cleared by the chain 123; a negated inline predicate 512 (1906 B); a named `blocked` bool negated
// 511; a predicate with early returns 499, with a result local 500; the actor lookup ahead of the result test 500, at
// the function's top 478 (1906 B), first in the else arm 523 (1911 B). Next: a tail form whose second address is not
// the same base and offset as the entry read, without the extra `lea`.
// @retail 0x1aab50
bool __stdcall function_1aab50(long arg_0, s_slot *arg_1)
{
	s_1aa0d0 *local_0 = (s_1aa0d0 *)arg_1;
	bool local_2;
	if (local_0->field_13)
		local_2 = false;
	else
	{
		local_2 = !local_0->field_14 && !local_0->field_2d;
		if (local_2)
		{
			s_actor_view *local_1 = actor_get(arg_0);
			s_1aab50 *local_3 = (s_1aab50 *)function_1e4f90(arg_0);
			s_prop_node_view *local_4 = NULL;
			if (local_3)
			{
				if (local_1->prop_index != NONE)
				{
					local_4 = prop_node_get(local_1->prop_index);
					real local_5 = 3.402823466e+38f;
					bool local_6 = true;
					if (!local_0->field_12 && !local_0->field_17 && !local_0->field_18)
					{
						if (local_1->unknown225 || !function_1e2030(arg_0))
							local_5 = local_3->field_10;
						if (local_4->unknown28 > local_5 && function_1e2030(arg_0))
						{
							local_0->field_14 = true;
							goto local_7;
						}
					}
					else
						local_6 = false;
					local_0->field_2c = true;
					if (local_6 && !((s_prop_state_64 *)function_25d690((s_prop_datum *)local_4))->unknown64 && local_3->field_1c > local_4->unknown28)
					{
						local_0->field_10 = 0x10;
						local_0->field_14 = true;
					}
				}
				else
					local_0->field_2c = false;
			}
		local_7:
			if (local_0->field_12)
				local_0->field_13 = local_1->unknown018 == NONE || !function_110ab0(local_1->unknown018);
			else if (!local_0->field_18)
			{
				s_1aa0d2 *local_8 = (s_1aa0d2 *)function_25d690((s_prop_datum *)local_4);
				s_prop_view_fields *local_9 = (s_prop_view_fields *)function_25d740((s_prop_node *)local_4);
				bool local_10 = false;
				vector3f local_11;
				if (0.8f > local_4->unknown28)
				{
					local_11 = local_9->unknown2c;
					local_10 = true;
				}
				else
				{
					real local_12 = (real)sqrt(length_sq3f(&local_8->field_1c));
					s_ai_object *object = ai_object_get(local_1->unknown018);
					real local_14 = 0.0f;
					if (local_12 > 0.0f)
						local_14 = (1.0f + dot3f(&local_8->field_1c, &local_9->unknown2c) / local_12) * 0.5f;
					long local_15 = local_0->field_30;
					point3f predicted;
					point_offset_along_vector(&local_8->field_4, &local_8->field_1c, (real)local_15 * g_510c54->rate * local_14, &predicted);
					vector3d_from_points3d(&local_1->position, &predicted, &local_11);
					real local_17;
					if (0.0f > dot3f(&local_9->unknown2c, &local_11))
					{
						local_17 = 0.0f;
						local_11 = local_9->unknown2c;
					}
					else
					{
						local_17 = function_30bf0(&local_11);
						if (local_17 == 0.0f)
							local_11 = local_9->unknown2c;
					}
					if (!local_0->field_17)
					{
						if (local_3->field_1c > local_17 && !function_25d9b0(local_1->prop_index) && !((s_prop_state_64 *)local_8)->unknown64)
						{
							local_0->field_14 = true;
						}
						else if (local_3->field_20 > local_17)
						{
							real local_19 = local_3->field_28;
							real local_20;
							real minimum_speed;
							vector3f local_22;
							/* retail reuses the speed variable as the vertical speed output and stores that result below */
							if (function_fa1a0(local_19, 1.0f, &local_1->position, &local_8->field_4, &minimum_speed, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20) ||
								(local_3->field_2c > minimum_speed && function_fa1a0(minimum_speed + 0.03f, 1.0f, &local_1->position, &local_8->field_4, NULL, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20)))
							{
								if (normalize2d((point2f *)&local_22) == 0.0f)
								{
									local_22 = local_1->unknown290;
									if (normalize2d((point2f *)&local_22) == 0.0f)
										local_22 = *g_4687a8;
								}
								local_0->field_24 = local_20;
								local_0->field_18 = true;
								local_0->field_1c = *(point2f *)&local_22;
								local_0->field_28 = local_19;
							}
						}
					}
					else if (local_0->field_2e)
					{
						if (local_0->field_34 > local_17)
							local_10 = true;
						else if (0.0f > local_17)
						{
							vector3f rel_vel;
							vector3d_from_points3d((point3f const *)&object->velocity, (point3f const *)&local_8->field_1c, &rel_vel);
							if (dot3f(&rel_vel, &local_11) > 0.7f)
								local_10 = true;
						}
					}
					else
					{
						if (0.5f > local_17 - dot3f(&local_11, &object->velocity) * (real)local_15 * g_510c54->rate)
							local_10 = true;
					}
				}
				if (local_0->field_18 || (local_10 && !local_0->field_2e))
				{
					point2f local_25 = *(point2f const *)&local_11;
					if (normalize2d(&local_25) > 0.0f)
					{
						real local_26 = local_0->field_17 ? 0.0f : 0.95f;
						if (local_26 > local_1->unknown290.i * local_25.x + local_1->unknown290.j * local_25.y)
						{
							local_0->field_18 = false;
							goto local_27;
						}
					}
				}
				if (local_10)
				{
					s_unit_request local_28;
					memset(&local_28, 0, sizeof(local_28));
					local_28.type1a.unknown4 = 0;
					local_28.type = 0x1a;
					point2f *local_29 = (point2f *)(local_28.arguments + 4);
					*local_29 = *(point2f *)&local_11;
					local_28.type1a.unknown6 = true;
					if (normalize2d(local_29) == 0.0f)
					{
						*local_29 = *(point2f *)&local_1->unknown290;
						if (normalize2d(local_29) == 0.0f)
							*local_29 = *g_468778;
					}
					if (function_e6900(local_1->unknown018, &local_28))
					{
						unit_submit_entry_request(0x13, NONE, local_1->unknown018, 0xd, NULL);
						local_0->field_12 = true;
					}
				}
			}
		local_27:
			long local_30 = g_510c54->game_time;
			if (!local_0->field_12 && !local_0->field_18)
			{
				if (local_0->field_17)
				{
					if ((real)local_0->field_1a * g_510c54->rate > 0.5f)
						local_0->field_14 = true;
				}
				else
				{
					real local_31 = (real)g_510c54->field_2_3 * local_3->field_14;
					long local_32 = real_to_long(local_31);
					if (local_30 >= local_0->field_c + local_32)
						local_0->field_14 = true;
				}
			}
			if (!local_0->field_12 && !local_0->field_17 && !local_0->field_18)
				function_1a9d80(arg_0, local_3->field_1c, &local_0->field_2c, &local_0->field_2d);
			else
				function_1f4280(arg_0);
			if (!local_0->field_17 && !local_0->field_18 && !local_0->field_12)
				function_1a9e00(arg_0, local_0->field_34, local_0->field_2d);
		}
	}
	return local_2;
}

// @retail 0x1a9ec0
short __stdcall function_1a9ec0(long arg_0)
{
	extern long function_146650(void);
	s_actor_view *local_0 = actor_get(arg_0);
	s_actor_tag_entry *local_1 = (s_actor_tag_entry *)function_1e4f90(arg_0);
	long local_2 = 0;
	if (local_1 && local_0->prop_index != NONE && !function_25d9b0(local_0->prop_index))
	{
		long unit_index = local_0->unknown018;
		if (!function_110ab0(unit_index))
		{
			s_ai_object *local_3 = ai_object_get(local_0->unknown018);
			if (!(local_3->flags19 & 1) || (!(local_3->flags19 & 2) && (local_1->flags & 1)))
			{
				s_prop_node_view *local_4 = prop_node_get(local_0->prop_index);
				s_prop_state_view *local_5 = (s_prop_state_view *)function_25d690((s_prop_datum *)local_4);
				s_prop_view_fields *local_6 = (s_prop_view_fields *)function_25d740((s_prop_node *)local_4);
				vector3f const *facing = &local_0->unknown290;
				if ((local_0->unknown229 || !((s_prop_state_64 *)local_5)->unknown64) && local_4->unknown27 >= 1)
				{
					if (local_0->unknown225)
						local_2 = 3;
					else
					{
						bool choose_four = !function_1e2030(arg_0) || (local_6 && local_1->unknown0c > local_4->unknown28 &&
							-0.4f > local_6->unknown2c.k * facing->k + local_6->unknown2c.j * facing->j + local_6->unknown2c.i * facing->i &&
							!local_0->unknown264 && function_10f340(local_0->unknown018, 0x7000101, 0xa0005b9));
						if (choose_four)
						{
							local_2 = 4;
						}
						else if (local_5->unknown3c == NONE && local_1->unknown04 >= local_4->unknown28 &&
							(local_0->times[3] == NONE || (real)(function_146650() - local_0->times[3]) * g_510c54->rate > function_1e9700(0x15) * local_1->unknown18))
						{
							real local_8 = function_1c9ee0(local_1->unknown08);
							if (local_8 > function_259a0(&g_4e7408->unknown0))
								local_2 = 3;
						}
					}
				}
			}
		}
	}
	return (short)local_2;
}

bool unit_animation_get_timing(long arg_0, long arg_1, long arg_2, short *arg_3, real *arg_4, short *arg_5, real *arg_6);
long function_1e4a50(long arg_0);

struct s_1aa750
{
	byte field_0[4];
	real field_4;
};

struct s_1aa751
{
    long field_0;
    short field_4;
    byte field_6[3];
    char field_9;
    bool field_a;
    byte field_b[0x24 - 0xb];
    short field_24;
    short field_26;
    real field_28;
    real field_2c;
};

// @retail 0x1aa750
bool __stdcall function_1aa750(long arg_0, s_slot *arg_1, bool arg_2)
{
	bool local_11;
	s_actor_view *local_0 = actor_get(arg_0);
	s_1aa0d1 *local_1 = (s_1aa0d1 *)function_1e4f90(arg_0);
	s_1aa751 *local_3 = (s_1aa751 *)((byte *)arg_1 + 0xc);
	s_ai_object *local_2 = ai_object_get(local_0->unknown018);
	local_11 = false;
	if (!((local_2->flags19 & 1) && ((local_2->flags19 & 2) || !(*(byte *)local_1 & 1))))
	{
		short local_4 = 0;
		short local_5 = 0;
		real local_6 = 0.0f;
		real local_7 = 0.0f;
		memset(local_3, 0, 0x30);
		local_3->field_0 = g_510c54->game_time;
		local_3->field_4 = NONE;
		local_3->field_a = (local_2->flags19 & 1) != 0;
		local_3->field_26 = 0;
		local_3->field_2c = 0.0f;
		if (local_1)
		{
			local_3->field_28 = local_1->field_c;
			long unit_index = local_0->unknown018;
			long local_8 = arg_2 ? 0xa000040 : local_3->field_a ? 0xe00067d : 0x500000a;
			if (unit_animation_get_timing(unit_index, 0x7000101, local_8, &local_4, &local_6, &local_5, &local_7))
			{
				short local_16 = local_4;
				if (local_16 == NONE)
				{
					if (arg_2)
					{
						local_6 = 0.0f;
						local_16 = 0;
					}
					else
					{
						local_16 = local_5 / 2;
						local_6 = local_7 * 0.5f;
					}
				}
				local_3->field_24 = local_16;
			}
			else
				local_3->field_24 = 0;
			local_3->field_9 = 0;
			if (local_0->prop_index != NONE)
				function_1fb7e0(0x1f, arg_0, NULL, prop_node_get(local_0->prop_index)->object_index, NONE);
			if (!arg_2)
			{
				s_1aa750 *local_9 = (s_1aa750 *)function_1e4a50(local_0->unknown054);
				real local_10 = 0.0f;
				if (local_9)
					local_10 = local_9->field_4 + 0.2f;
				local_10 += local_6;
				local_3->field_28 = local_3->field_28 > local_10 ? local_3->field_28 : local_10;
				local_8 = local_3->field_a ? 0xe00067d : 0xc0006cd;
				real local_15 = 0.0f;
				short local_14;
				real local_13;
				short local_12 = 0;
				unit_index = local_0->unknown018;
				if (unit_animation_get_timing(unit_index, 0x7000101, local_8, &local_12, &local_13, &local_14, &local_15))
				{
					local_3->field_26 = local_12;
					local_3->field_2c = local_15;
				}
			}
			local_11 = true;
		}
	}
	return local_11;
}
