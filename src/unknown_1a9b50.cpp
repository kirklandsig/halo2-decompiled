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

long g_46f3b4 = 0x7c0;

// retail sets mask at start-up (0x3779e0) from the constant at 0x46f3b4
s_slot_handler_2 g_47daa8 =
{
	{
		0x10, 2, 0, -2, 0,
		function_1a9ec0, function_1a9cf0, function_1aa990, function_1c04c0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)function_1aa0d0, 0, function_1aa6e0
};
static c_slot_mask_initializer initialize_mask_47daa8(g_47daa8.head.mask, g_46f3b4);

long g_46f3b8 = 0x7c0;

// retail sets mask at start-up (0x3779f0) from the constant at 0x46f3b8
s_slot_handler_2 g_47daf8 =
{
	{
		0x11, 2, 0, -2, 0,
		function_1aa9f0, function_1a9cf0, function_1ab380, function_1ab3a0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)function_1aab50, function_1ab2c0, function_1ab300
};
static c_slot_mask_initializer initialize_mask_47daf8(g_47daf8.head.mask, g_46f3b8);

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
// M3 lane 15 r212 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, MATCH each run; control
// 280 at 1557 B, aligned 101). Allocator reading: the prop pointer's web from its NULL start is uncoloured (cost not
// positive), as before. Forms: the prop pointer left unset at its declaration and set to NULL in the no-prop arm 266
// (1561 B, aligned 101: the NULL store drops out, the pointer is still kept in arg_1's home, and retail sets it NULL
// ahead of the index test, so positional and an initialiser moved into an arm, not kept); the unit index named in
// the far arm only (the field_12 arm reading the actor) 364 (1560 B, aligned 91); both 376 (1567 B, aligned 66); the
// pointer chosen by a conditional on the index with `if (local_3)` as the prop test 431 (1574 B); the pointer unset
// on the no-prop path with the far arm tested on the prop index again 204 (1559 B, aligned 109: positional only,
// retail keeps the NULL start and the pointer test), that with the NULL in the no-prop arm 377. Body unchanged.
// M3 lane 8 r300 (fast with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run; control
// 280 at 1557 B). Retail also keeps the weight in arg_1's home and reloads arg_0 into EDI at the join for the three
// closing calls, where ours reads arg_0 at each call. Forms: the 0.866 test through the shared header's planar dot
// helper (facing first) 278 (1557 B, a gain of 2, not kept), with the facing second 278; that with the weight and
// direction dots through dot3f 278; that with every dot through the two helpers, the -0.4 one included, 382 (first
// difference +0x2); the planar helper with the unit index read from the actor at both calls 389 (1563 B). Body
// unchanged.
// M3 lane 11 r228 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750,
// 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and 0x1f4280, all MATCH each run; control 280 at 1557 B, aligned 101,
// masked 41). Reading: retail keeps the view and the facing pointer in one register (EDI: `add edi, 0x2c` falls inside
// the -0.4 dot, whose k and j loads are folded onto the view and whose i load reads the facing pointer), which leaves EBX
// for the prop pointer; ours defines the facing pointer while the view is still live for the dot, so the two interfere,
// the facing pointer (152) takes EDI, the view (44) EBX, and the prop pointer's main piece is left uncoloured. Forms: the
// -0.4 dot read through the facing pointer 413 (1562 B, frame 0x44); as dot3f(facing, &actor->unknown290) 370 (1558 B),
// with the arguments swapped 370, with the weight dot as dot3f(direction, facing) too 370 (same code); the FLT_MAX limit
// declared ahead of the game-time local 280 (same code); diagnostic, the dot's k and j through the view and its i
// through the facing pointer 385 (1562 B, masked 36). Body unchanged.
// M3 lane 1 r235 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run;
// control 280 at 1557 B). The unit index read from the actor at both 0x110ab0 calls, the first facing dot as
// `dot3f(local_8, &local_0->unknown290)` and the weight dot as `dot3f(local_20, local_8)` 412 (1549 B: retail's length and
// `xor ebx, ebx` prop pointer, but the facing pointer ranks 176 over the slot's 157 and takes ESI, the slot EBP, the
// actor EDI with a spill, frame 0x44). On it: the weight dot's arguments swapped 412; the 0.866 test written x then y,
// vector first 412; the weight dot written out 412; the first dot's arguments swapped 412 (the same code each). Body
// unchanged.
// M3 lane 13 r225 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, MATCH each run; control
// 280 at 1557 B). Retail tests field_12 a second time ahead of the 0x1a9e00 call, as ours does. Forms: the two closing
// calls in one else arm (the second field_12 test gone) 296 at 1549 B (retail's length, but not retail's tail); the
// second prediction's scale in its own local (local_12 not reused) 280 (same code); the far arm's length initialised to
// zero at its declaration 399 (1569 B, first difference +0x2); the first arm's field_15 store after the two copy
// components 279 (a gain of 1, under the bar); the 0x30bf0 limit test written positively with the goto in its else 280
// (same code). Body unchanged.
// M3 lane 11 r235 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run;
// control 280 at 1557 B). Forms: the datum's point named as a point pointer for both prediction blocks 383 (1560 B);
// the actor's position named the same way 383 (1560 B); the field_12 test written `if (!field_12) { if (prop) ... }
// else` with the index arm last 389 (1563 B); the copy vector declared at the top of the prop arm 280; the 0.866 dot
// written point-first (`y * j + x * i`) 280 (the same code each). Body unchanged.
// The prop still spills at ESP+0x58. Separate prediction and request directions, reusing the
// prediction for both limits or keeping two, with cached unit then direct unit reads and dot3f
// for each pair: copy on success 384/372/384/372, select by length 361/314/361/316, only select
// inside the first limit 380/322/380/324, start facing and replace on success 356/408/356/408.
// The 314 has the 0x40 frame and EBX prop but loses 34 bytes. The 372 has a 0x44 frame.
// The prop still spills to ESP+0x58. With the unit read once / per call with dot3f,
// planar_scale and vector3f_scale for reversal both give 280 / 411. One vector2f view for
// reversal, angle and request 386 / 373. Coordinate array copies on the dot form 414.
// Fallback only inside the first limit with conditional length 385 / 316 or guarded
// normalization 390 / 314. The latter dot forms recover EBX and EDI but cut 41 / 40 bytes.
// dot_product2d_stepwise alone 278 (NOT kept: two points), on the 373 form 373, with
// shared point and vector helpers 370. Per-arm unit locals on 373 give 357, with the
// conditional length and fallback at acceptance 299 (0x40 frame, 1513 bytes).
// M3 lane 3 r383 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run;
// control 280 at 1557 B, aligned 101, masked 41). Allocator reading as before: the prop pointer's main piece is left
// uncoloured and the view takes EBX; a forced-ranking search over 40 decisions found nothing under 280 (splitting the
// prop's main piece at any block end leaves 280). Forms: the prop index named in a local for the test and the lookup
// 280, declared ahead of the prop pointer 280 (same code each); the lookup kept in a pointer of its own, the distance
// test read through it and the prop pointer set from it at the arm's end 390 (1560 B); the actor index named at the
// join for the three closing calls 280 (same code), with the prop index local too 280. On lane 3 r321's form
// (re-measured 414 at 1549 B): with the prop index local 411 (aligned 198, masked 34), with the join's actor index
// local 414 (same code). Body unchanged.
// M3 lane GB r126 (21 compiled untried clean single-file fast trials with all 14 matched peers 0x265d30, 0x25d740,
// 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and
// 0x1f4280 MATCH every run, 0 caveats on 0x1aa0d0; control 280 at 1557/1549 B, +0x32, fr=0x40, 411/411 insns, al=101,
// mk=41): on HEAD, existing `vector3f_add_scaled` + `vector3d_from_points3d` at the second prediction only 270
// (`1557 B, al=89, mk=37`, NOT kept: asymmetric across the two parallel prediction blocks, since applying the same
// helpers to both regresses to 342; held as a patch; same 270 with a `point3f` local in `j, k, i` at the first
// prediction); adding the `i`-first angle dot and a file-local inline ticks-to-seconds helper 266 (`1557 B, al=85,
// mk=35`, NOT kept: asymmetric second-prediction helpers plus operand-order swap, held as a patch); existing
// `vector3f_add_scaled` + `vector3d_from_points3d` at both predictions 342 (`1554 B, al=101, mk=52`; same 342 with a
// shared `point3f`, or with `dot3f` and `i`-first angle `al=97, mk=50`); file-local inline ticks-to-seconds helper
// alone 280 (same code); file-local inline 2-site prediction helper 345 (`1552 B`); `vector3f` velocity copies before
// both predictions 460 (`1619 B`) or the second only 426 (`1594 B`); scaled-vector + `vector3f_add` +
// `vector3d_from_points3d` at both predictions 403 (`1574 B, al=96`); file-local `static inline` normalization
// fallback helper 440 (`1500 B`) and prop-visibility helper 504 (`1450 B`, both stay calls). On lane 3 r321's 1549 B
// form: `vector3f const &` for the facing vector 412 (`1549 B, fr=0x44`); a `bool *` tail pointer for `field_2d`, and
// file-local `__forceinline` angle, request, and combined angle-plus-request helpers taking `&local_9`, all tie 414
// (same code; `static inline` combined helper stays a call, 696 at `1241 B`); all `dot3f` + both prediction helpers +
// `i`-first angle + ticks helper 413 (`1549 B, mk=46`); velocity value copies at both predictions 476 (`1604 B`).
// Body unchanged.
// M3 lane GC r64 (51 compiled untried fast trials with all 14 matched peers 0x265d30, 0x25d740, 0x25d690, 0x1e4f90,
// 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and 0x1f4280 MATCH every run,
// 0 caveats on 0x1aa0d0; control 280 at 1557/1549 B, +0x32, fr=0x40, al=101, mk=41): on HEAD: splitting the `field_14`
// `||` test into `if (...) field_14 = true; else if (...) field_14 = true;`, `memcpy` for both planar copies, arm-1
// `local_8->i * -1.0f`, and a named actor-facing pointer all tie 280; first prediction in `i, j, k` 343. On lane 3
// r321's 1549 B form (direct `local_0->unknown018` at both `0x110ab0` calls + `dot3f(&local_7->unknown2c,
// &local_0->unknown290)`): splitting `field_14` alone 414, plus `point_offset_along_vector` + `vector3d_from_points3d`
// + `dot3f` 413, plus `field_15` `if/else` 398, plus structured `bool` without `goto` 410 (`mk=32`), plus split early
// return guards 415-416, plus a one-use `unit_index` local in the `field_12` arm 362 (`1550 B, mk=22`, same with
// outer `local_9`); `memcpy` planar / all copies or a `vector3f`/`point2f` union view 414; actor-facing pointer 411;
// inner `unit_index` local 353; `facing` still outranks `slot` (`fr=0x44`, `slot` in EBP) whenever planar copies move
// integers. Adding the split `field_14` `if/else if` to lane 7 r268's member-wise planar form (305 at 1549 B) flips
// `slot` above `actor` and recovers all four retail callee-saved registers (`ESI=slot, EBP=actor, EBX=prop,
// EDI=arg_0/view/facing` with `add edi, 0x2c`) at exact `1549/1549 B`, `fr=0x40`, score 276 (`al=128, mk=45`; with
// `field_15` `if/else` at arm 3 / both 273 / 275; with `point_offset_along_vector` + `vector3d_from_points3d` + `dot3f`
// 279, `al=110, mk=35`; with `field_15` ahead of copy at arm 2 271 / 268; with a one-use `unit_index` local in the
// `field_12` arm 237 at `1561/1549 B, al=108, mk=25`, recovering `mov ebp, [ebp+0x18]`, `xmm4`, and unmerged arm-2
// copy, or 264 with `point_offset_along_vector`/`vector3f_add_scaled`, or 242 with one-use locals in both arms,
// `mk=21`): NOT kept (match-only parts: float planar copies where retail moves integers, and one-use `unit_index`
// local; held as a patch).
// M3 lane GC r67 (44 compiled untried fast trials across 3 batches with all 14 matched peers 0x265d30, 0x25d740,
// 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and
// 0x1f4280 MATCH and 0 caveats every run; control 280 at 1557/1549 B, +0x32, fr=0x40, ins=411/411, al=103, mk=47;
// body unchanged): on HEAD, `type1a.unknown4` ahead of `type` with `local_18` ahead of the copy ties 280 (identical
// code); dropping `local_8` 295 (`1561 B, fr=0x44`), dropping `local_20` 372 (`1549 B, fr=0x3c`, recovers `add edi,
// 0x2c`), dropping both 386 (`1536 B`); existing `point_offset_along_vector` + `vector3d_from_points3d` + `dot3f` +
// `i`-first `0.866` dot + request order 342 (`1554 B`); by-value `point2f` helper 409 (`1602 B`); single-exit `bool
// result` 410 (`1563 B`). On `r321` + split `field_14`: a file-local inline or force-inline by-value `point2f` helper
// reading `v->i`/`v->j` recovers all four retail callee-saved registers (`ESI=slot, EBP=actor, EBX=prop, EDI=view/
// facing` with `add edi, 0x2c`) at 309 (`1580 B, fr=0x44, al=94, mk=51`, same by reference; with dropped `local_8` 382,
// `al=56, mk=36`; with clean vector/dot helpers 312, `al=79, mk=37`; with both 452, `al=93, mk=42`), whereas returning
// `*(point2f const *)v`, `*(point2f const *)&local_9`, two 4-byte `memcpy`s, or a diagnostic two-`long` copy helper
// all stay at 414 (`1549 B, fr=0x44`, `413` with clean helpers, `mk=44`), and converting only `local_16` or only
// `local_17` to float member-wise gives 406 (`fr=0x44`) each — proving that reading both sites as floats (`movss`)
// rather than avoiding the `point2f *` cast is what flips `facing` below `slot`; member-wise float copies or a
// `(point2f *, real, real)` setter on `r321` + split `field_14` + clean vector/dot helpers both hit 279 (`1549/1549 B,
// +0x32, fr=0x40, al=107, mk=39`, NOT kept: float planar copies and -1). Other forms on `r321` + split `field_14`:
// direct `(s_1aa0d0 *)arg_1` 411 (`1549 B, mk=33`), `dot3f(local_8, ...)` at Arm 1 412 (`1549 B`), `local_2` inside
// `if (local_1)` / nested slot guards / outer `local_9` / request order 414 (`398` with `field_15` `if/else` at both
// arms), single-exit `bool result` + request order 375 (`1549 B`), dropping `local_8` / `local_20` / both 386/412/383,
// `local_8` scoped to Arm 3 424. Body unchanged at 280.
// M3 lane GD r73 (24 compiled untried fast trials across 3 batches with all 14 matched peers 0x265d30, 0x25d740,
// 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and
// 0x1f4280 MATCH every run, 0 caveats on 0x1aa0d0; control 280 at 1557/1549 B, +0x32, fr=0x40, ins=411/411; body
// unchanged): on HEAD, sibling-style `bool` without `goto` (set in all four success arms), dropping `local_18`, and
// declaring `local_20` bare ahead of `local_8` all tie 280 (same code); `switch (local_2->field_15)` for the 0/2/3
// angle guard 283. On `r321` + split `field_14`: `switch (local_2->field_15)`, nested `!local_2->field_2e`, dropping
// `local_18`, declaring `local_20` bare ahead of `local_8`, a file-local inline ticks-to-seconds helper, and a
// file-local inline wrapper around `unit_submit_entry_request` all tie 414 (`1549 B, fr=0x44`); dropping `local_8`
// with `dot3f` at all three dots (alone or with `point_offset_along_vector` + `vector3d_from_points3d`) 435 (`1575 B`);
// structured `bool` without `goto` (initial false or initial true) 411 (`1549 B`). A file-local inline wrapper around
// `function_110ab0` drops `r321` + split `field_14` from 414 to 364 at exact `1549/1549 B` (`fr=0x44`, recovering
// `mov reg, [actor+0x18]`, the `0.866` angle dot, and the `0.8` copy registers; same 364 with the ticks and
// entry-request wrappers, with bare `local_20`, or with swapped weight `dot3f`; 365 with `point_offset_along_vector` +
// `vector3d_from_points3d` with or without `local_12`; 372 with direct `(s_1aa0d0 *)arg_1` or `bool` without `goto`;
// 420 dropping both `local_8` and `local_20`); initializing `local_20` ahead of `local_8` on that base scores 402
// (`1560 B, ins=411/411`, recovering retail's weight-dot operand order in `xmm4` and Prediction 1's 3-component
// velocity preload in `xmm1..xmm3`/`xmm5` while evicting `prop` from `EBX`). Body unchanged at 280.
// M3 lane 3 r385 (H2M_FAST with 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80 and 0x1a9e00, all MATCH each run;
// control 280 at 1557 B, aligned 101, masked 41). Allocator reading unchanged: the view takes EBX ahead of the prop
// pointer (44 against 24 in that pass), which then has no register. Pairs of earlier leads on the prop pointer declared
// with its NULL at the function top (re-measured alone 261 at 1561 B, a moved declaration): with the unit index named
// only in the field_12 arm 306 (1552 B); with the -0.4 facing dot through the facing pointer 414 (1562 B); with the
// absent-prop arm first 275 (1560 B); with the direction pointer initialised ahead of the facing pointer 376 (1561 B);
// with the field_12-arm unit index and the facing dot through the facing pointer 416 (1569 B). Body unchanged.
// M3 lane GC r75 (23 compiled untried single-file fast trials across 2 batches with all 14 matched peers 0x265d30,
// 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030, 0x1469f0, 0x10f340, 0xe6900,
// 0x114b60 and 0x1f4280 MATCH and 0 caveats every run; control 280 at 1557/1549 B, +0x32, fr=0x40, ins=411/411,
// al=91, mk=36; body unchanged): on HEAD, a file-local inline wrapper around `function_110ab0` and nested `0.866`
// `normalize2d` `if` tie 280; `local_8` moved into Arm 3 (`local_7->unknown2c` in Arms 1-2) 247 (`1558 B, al=111,
// mk=55`, NOT kept: moved declaration and worsens `al`/`mk`); `field_15` `if/else` at both arms 294; nested
// `!local_0->unknown225` 374 (`1549 B`); direct `local_0->unknown018` at both `0x110ab0` calls alone 389 (`1563 B`).
// On `r321` + split `field_14` + file-local inline `function_110ab0` wrapper (`364`, `1549/1549 B, fr=0x44`):
// merging Arm 3's two `*local_8` fallbacks (with `local_13 = 0.0f` pre-init or arm-only) drops `facing` below `slot`
// with integer planar copies and recovers all four retail callee-saved registers (`ESI=slot, EBP=actor, EBX=prop,
// EDI=arg_0/view/facing` with `add edi, 0x2c`, `fr=0x40`, matching rows `0..169` and `275..410` byte-for-byte) at
// 273 (`1520/1517 B, al=85/83, mk=49/39`, NOT kept: drops retail's second `*local_8` copy and 1-caller wrapper);
// direct k-j-i `-0.4f` dot 262 (`1555 B, al=97, mk=42`, NOT kept: 1-caller wrapper and worsens `al`/`mk`); `local_3`
// `NULL` in `else` 337 (`1549 B`); all three `dot3f`, nested `0.866` angle `if`, 3-site inline `vector3f` copy
// helper, and positive `field_38 > function_30bf0` with `goto` in `else` all tie 364 (`1549 B`); inline scale in
// `point_offset_along_vector` + `vector3d_from_points3d` (no `local_12`) 365 (`1549 B, al=145, mk=30`); `dot3f` +
// `field_15` `if/else` + Arm-2/request order 373; `dot >= 0.0f` first 376 (`1549 B`); `field_15` `if/else` 398
// (`1549 B`); Arm-1 unary `-` 402; `local_8` in Arm 3 407; split early returns (2 or 4 `if`s) 410 (`1551 B`);
// `local_13 = 0.0f` keeping both fallbacks 411 (`fr=0x48`). Body unchanged at 280.
// M3 lane GD r79 (54 untried compiled single-file fast trials across 5 batches — 52 clean + 2 float-planar diagnostics —
// with all 14 matched peers 0x265d30, 0x25d740, 0x25d690, 0x1e4f90, 0x1a9d80, 0x1a9e00, 0x1a9ec0, 0x1aa750, 0x1e2030,
// 0x1469f0, 0x10f340, 0xe6900, 0x114b60 and 0x1f4280 MATCH and 0 caveats on 0x1aa0d0 every run; control 280 at
// 1557/1549 B, +0x32, fr=0x40, ins=411/411, al=198, mk=35; body unchanged): on HEAD, matched-sibling `0x1aab50` request
// order (`type1a.unknown4` before `type`, `point2f const *` planar copy, `i`-first `0.866` dot, `local_13 = 0.0f` before
// `*local_8`) and `vector2f` + `dot_product2d_stepwise` planar form each hit 276 (`1557 B, al=194/195, mk=35`, -4 under
// bar); `long` tick locals, `&local_2->field_2d` tail pointer, `s_1aa0d0 &` slot reference, and limit-first + split
// `field_14` + `local_13 = 0.0f`-first all tie 280 (same code); `0x1aab50` `long` ticks + `point_offset_along_vector` +
// `vector3d_from_points3d` 345 (`1552 B`); dropping `local_20` with `point_offset_along_vector` (or `vector3f_add_scaled`)
// + `vector3d_from_points3d` at both predictions 386 (`1562 B, fr=0x40, mk=24`, 378 raw dots `mk=29`). On `r321` + split
// `field_14` (`414`, `1549 B, fr=0x44, mk=53`): dropping `local_20` alone (keeping `local_8`) and passing `&local_6->field_1c`
// directly to `magnitude3d`, `dot3f`, and `point_offset_along_vector` + `vector3d_from_points3d` at both predictions (or
// `vector3f_add_scaled`) matches retail's Prediction 1 and Prediction 2 velocity preloads and `xmm0..xmm5` allocation at
// exact `1549/1549 B` (`370`, `mk=14`, `ebx=1`; `362` with raw weight/sign dots `mk=20`; same `370` without split
// `field_14`, with a 2-site inline ticks-to-seconds helper, with shared `predicted`/scale, or with `planar_scale`,
// `local_9` moved before `local_8`/outer scope, or `memcpy` planar/all copies; `371` with `vector2f` planars; `372` with
// `&local_7->unknown2c` in weight/sign `dot3f` or `bool` submit; `379` with `field_15` `if/else`; `411` with `dot3f(local_8,
// ...)`). Adding a file-local inline wrapper around `function_110ab0` on that base drops masked diffs to `9` (`397`,
// `1553 B`), and combining it with `vector2f` + `dot_product2d_stepwise` drops masked diffs to `6` (`406`, `1554 B, al=241,
// mk=6, ebx=1`: 405/411 masked instructions match retail, leaving only the 6 actor-spill/prologue-rotation instructions
// from `facing` outranking `slot`; same `406`/`mk=6` with `&local_7->unknown2c` in weight dot or fallbacks, or typed
// `s_1aa0d0 *` parameter; `391`/`422`/`423` with `field_15` `if/else` / early returns). Dropping both `local_8` and
// `local_20` (exact `0x1aab50` style) 436 (`mk=23`, evicts prop from `EBX`); `local_8` in Arm 3 only 437 (`mk=20`);
// `r321` + `0x1aab50` `long` ticks + helpers 413 (`1549 B`); stacked slot-split forms on `r321` 409–415. Diagnostics
// (NOT kept: float planar copies where retail moves integers, held as a patch): float planar copies on the `mk=14` base
// recover `fr=0x40, ebx=1, edi=1` at 289 (`1558 B, mk=16`), and with the file-local inline `function_110ab0` wrapper hit
// 167 (`1561 B, +0x14, fr=0x40, ins=411/411, mk=13`, swapping only `actor`/`slot` in `ESI`/`EBP`). Body unchanged at 280.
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

struct s_1aa751
{
	long field_0;
	short field_4;
	bool field_6;
	bool field_7;
	bool field_8;
	char field_9;
	bool field_a;
	bool field_b;
	bool field_c;
	byte field_d;
	short field_e;
	point2f field_10;
	real field_18;
	real field_1c;
	bool field_20;
	bool field_21;
	bool field_22;
	byte field_23;
	short field_24;
	short field_26;
	real field_28;
	real field_2c;
};

// @retail 0x1aab50
bool __stdcall function_1aab50(long arg_0, s_slot *arg_1)
{
	bool local_2;
	if (((s_1aa0d0 *)arg_1)->field_13)
		local_2 = false;
	else
	{
		local_2 = !((s_1aa0d0 *)arg_1)->field_14 && !((s_1aa0d0 *)arg_1)->field_2d;
		if (local_2)
		{
			s_1aa751 *data = (s_1aa751 *)arg_1->unknownc;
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
					if (!data->field_6 && !data->field_b && !data->field_c)
					{
						if (local_1->unknown225 || !function_1e2030(arg_0))
							local_5 = local_3->field_10;
						if (local_4->unknown28 > local_5 && function_1e2030(arg_0))
						{
							data->field_8 = true;
							goto local_7;
						}
					}
					else
						local_6 = false;
					data->field_20 = true;
					if (local_6 && !((s_prop_state_64 *)function_25d690((s_prop_datum *)local_4))->unknown64 && local_3->field_1c > local_4->unknown28)
					{
						data->field_4 = 0x10;
						data->field_8 = true;
					}
				}
				else
					data->field_20 = false;
			}
		local_7:
			if (data->field_6)
				data->field_7 = local_1->unknown018 == NONE || !function_110ab0(local_1->unknown018);
			else if (!data->field_c)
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
					long local_15 = data->field_24;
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
					if (!data->field_b)
					{
						if (local_3->field_1c > local_17 && !function_25d9b0(local_1->prop_index) && !((s_prop_state_64 *)local_8)->unknown64)
						{
							data->field_8 = true;
						}
						else if (local_3->field_20 > local_17)
						{
							real speed = local_3->field_28;
							real local_19;
							real local_20;
							real minimum_speed;
							vector3f local_22;
							if (function_fa1a0(speed, 1.0f, &local_1->position, &local_8->field_4, &minimum_speed, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20) ||
								(local_3->field_2c > minimum_speed && function_fa1a0(minimum_speed + 0.03f, 1.0f, &local_1->position, &local_8->field_4, NULL, NULL, NULL, false, &local_22, NULL, NULL, NULL, &local_19, &local_20)))
							{
								if (normalize2d((point2f *)&local_22) == 0.0f)
								{
									local_22 = local_1->unknown290;
									if (normalize2d((point2f *)&local_22) == 0.0f)
										local_22 = *g_4687a8;
								}
								data->field_18 = local_20;
								data->field_c = true;
								data->field_10 = *(point2f *)&local_22;
								data->field_1c = local_19;
							}
						}
					}
					else if (data->field_22)
					{
						if (data->field_28 > local_17)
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
				if (data->field_c || (local_10 && !data->field_22))
				{
					point2f local_25 = *(point2f const *)&local_11;
					if (normalize2d(&local_25) > 0.0f)
					{
						real local_26 = data->field_b ? 0.0f : 0.95f;
						if (local_26 > local_1->unknown290.i * local_25.x + local_1->unknown290.j * local_25.y)
						{
							data->field_c = false;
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
						data->field_6 = true;
					}
				}
			}
		local_27:
			long local_30 = g_510c54->game_time;
			if (!data->field_6 && !data->field_c)
			{
				if (data->field_b)
				{
					if ((real)data->field_e * g_510c54->rate > 0.5f)
						data->field_8 = true;
				}
				else
				{
					long local_32 = real_to_long((real)g_510c54->field_2_3 * local_3->field_14);
					if (local_30 >= data->field_0 + local_32)
						data->field_8 = true;
				}
			}
			if (!data->field_6 && !data->field_b && !data->field_c)
				function_1a9d80(arg_0, local_3->field_1c, &data->field_20, &data->field_21);
			else
				function_1f4280(arg_0);
			if (!data->field_b && !data->field_c && !data->field_6)
				function_1a9e00(arg_0, data->field_28, data->field_21);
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
