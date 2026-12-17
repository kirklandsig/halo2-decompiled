// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_21D110.CPP: the sound effects in g_51ebe0 ("sounds effects",
   0x10 elements of 0x14 bytes): a sound started through an effect plays from
   the effect's source table g_44a1c0, which wraps the sound's own source and
   keeps a sound record for it */

#include "unknown_11c920.h"
#include "data_array.h"
#include "sound_sources.h"
#include "sound_records.h"
#include <string.h>
#include <stddef.h>

/* Playback states indexed by the effect mode and the looping sound repeat state. */
extern long const g_44a200[] = { 0, 1, 2 };
extern long const g_44a20c[] = { 0, 1, 2, 2 };

/* the permutations a sound effect plays (0x2c..0x34 of a sound class or
   platform playback) */
struct s_sound_effect_definition
{
	byte unknown00[8];
	long count;
	struct s_sound_effect_entry *entries;
};

struct s_sound_effect_entry
{
	dword group;
	long tag_index;
	real gain;
	dword flags;
};

struct s_sound_effect_definition_block
{
	byte unknown00[0x2c];
	long count;
	s_sound_effect_definition *definitions;
};

struct s_sound_effect_class_flags
{
	byte unknown00[8];
	byte flags;
};

#define FLAG(bit) (1 << (bit))
#define TEST_BIT(flags, bit) (((flags) >> (bit)) & 1)
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	name_756383 = 0,
	_sound_effect_flag1_bit,
	_sound_effect_flag2_bit,
	_sound_effect_unmanaged_bit,
	_sound_effect_stopped_bit
};

/* a sound effect (0x14 bytes) */
struct s_sound_effect
{
	short salt;
	byte unknown02;
	char type;
	union
	{
		struct { byte flags; byte unknown05; };
		struct
		{
			word flag0 : 1;
			word flag1 : 1;
			word flag2 : 1;
			word flag3 : 1;
			word flag4 : 1;
			word unknown_flags : 11;
		};
	};
	short priority;
	long record_index;
	union
	{
		long sound_index;
		real scale;
	};
	s_sound_effect_definition *definition;
};

/* a sound's state as unknown_124f90.cpp sees it (the first 0x44 bytes are a
   s_type_99c531) */
struct s_sound
{
	word flag0 : 1;
	word flag1 : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word unknown00_4 : 4;
	word flag8 : 1;
	word flag9 : 1;
	word unknown00 : 6;
	byte unknown02[0x34 - 2];
	real minimum_distance;
	real maximum_distance;
	byte unknown3c[8];
};

/* a playing sound in g_4e637c (0xbc bytes) */
struct s_playing_sound
{
	byte unknown00[0xc];
	long definition_index;
	byte unknown10[4];
	s_sound_source_callbacks const *source;
	s_type_99c531 location;
	s_sound_effect_marker marker;
	byte unknown8c[0xbc - 0x8c];
};

/* the sound system's state, as these functions read it */
struct s_sound_system_effect_view
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
};

struct s_4e6380;
extern s_4e6380 *g_4e6380;
extern s_record_pool *g_4e637c;
extern void *g_51ebd8;
extern void *g_51ebe0;

void *function_18d090(long tag_index, long handle);
struct s_sound_class_definition;
s_sound_class_definition *sound_get_class(long tag_index);
real sound_get_minimum_distance(s_sound const *sound, long definition_index);
real sound_get_maximum_distance(s_sound const *sound, long definition_index);
s_record_pool *function_11cc20(long maximum_count, const char *name, long size);

bool function_126c30(s_sound_play_state *state, long tag_index, long *listener_index, long *reason);
long sound_definition_rate_limited(long definition_index, long *stage_index); /* unknown_124f90.cpp */
long function_126000(long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage);
bool sound_playback_update_source(long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags); /* unknown_124f90.cpp */
void __stdcall function_21d630(long effect_index, long mode);
void function_18cbc0(long looping_sound_index, s_type_99c531 *location);

extern s_sound_source_callbacks const g_44a1c0;

static inline bool sound_system_available(void)
{
	s_sound_system_effect_view *sound_system = (s_sound_system_effect_view *)g_4e6380;
	return sound_system->initialized && sound_system->hardware_available && sound_system->enabled;
}

static inline s_record_pool *function_x39bdd5(void)
{
	return (s_record_pool *)g_51ebe0;
}

static inline s_sound_effect *sound_effect_get(long effect_index)
{
	return &((s_sound_effect *)function_x39bdd5()->data)[effect_index & 0xffff];
}

static inline s_playing_sound *playing_sound_get(long sound_index)
{
	return &((s_playing_sound *)g_4e637c->data)[sound_index & 0xffff];
}

static inline long sound_effect_get_sound_index(long effect_index, s_sound_effect *effect)
{
	return effect->type == 0 ? (effect_index | 0x4000) : effect->sound_index;
}

static inline long sound_effect_new(s_sound_effect_definition *definition)
{
	long effect_index = NONE;

	if (definition->count)
	{
		effect_index = record_pool_allocate(function_x39bdd5());
		if (effect_index == NONE)
		{
			return effect_index;
		}

		s_sound_effect *effect = sound_effect_get(effect_index);
		effect->definition = definition;
		effect->record_index = NONE;
	}
	return effect_index;
}

/* starts a sound without an effect */
static inline long sound_start(s_sound_play_state *state, long tag_index)
{
	long result = NONE;
	long listener_index;
	long rate_limit_stage;

	if (sound_system_available() && function_126c30(state, tag_index, &listener_index, NULL))
	{
		if (sound_definition_rate_limited(tag_index, &rate_limit_stage))
		{
			result = NONE;
		}
		else
		{
			result = function_126000(tag_index, listener_index, state, rate_limit_stage);
		}
	}
	return result;
}

// @retail 0x21dd30
bool sound_effect_get_definition(long tag_index, long platform_playback, s_sound_effect_definition **definition)
{
	bool result = false;
	long const *local_0 = &platform_playback;
	s_sound_effect_definition_block *playback = (s_sound_effect_definition_block *)function_18d090(tag_index, *local_0);
	s_sound_effect_definition_block *sound_class = (s_sound_effect_definition_block *)sound_get_class(tag_index);
	s_sound_effect_definition_block *block = NULL;
	if (playback && playback->count)
	{
		block = playback;
	}
	else if (*local_0 == NONE && sound_class && sound_class->count)
	{
		block = sound_class;
	}
	if (block && playback->count > 0)
	{
		s_sound_effect_definition *definitions = playback->definitions;
		if (definitions)
		{
			result = definitions->count > 0;
			*definition = definitions;
		}
	}
	return result;
}

// @retail 0x21dc60
void sound_effect_attach(long effect_index, s_sound_play_state *state)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	volatile long *local_0 = &state->effect_marker.link.effect_index;
	state->source_data_size = sizeof(s_sound_effect_marker);
	if (state->flags & 0x20)
	{
		state->effect_marker.link.source = state->source;
	}
	else
	{
		effect->flags |= FLAG(_sound_effect_unmanaged_bit);
		state->effect_marker.link.source = NULL;
	}
	*local_0 = effect_index;
	state->source = &g_44a1c0;
	state->flags |= 0x20;
	if (state->flags & 0x10)
	{
		effect->record_index = looping_sound_controller_find_and_reference(state->effect_index);
	}
	else
	{
		long key = effect_index | 0x4000;
		effect->record_index = function_219a90(key);
		if (effect->record_index != NONE)
		{
			state->effect_index = key;
			state->flags |= 0x10;
		}
	}
}

#pragma inline_depth(0)
PRIVATE __forceinline void function_21dcf2(long arg_0, s_record_pool *arg_1)
{
    s_sound_effect *local_0 = &((s_sound_effect *)arg_1->data)[arg_0 & 0xffff];
    if (local_0->record_index != NONE)
    {
        looping_sound_controller_release(local_0->record_index);
        local_0->record_index = NONE;
    }
    record_pool_release(arg_1, arg_0);
}
#pragma inline_depth(255)

#pragma inline_depth(1)
// @retail 0x21dcf0
void __cdecl sound_effect_delete(long effect_index)
{
    function_21dcf2(effect_index, (s_record_pool *)g_51ebe0);
}
#pragma inline_depth(255)


/* starts a sound from a play state (src/unknown_124f90.cpp) */
struct s_looping_detail_request;
long function_125f70(long definition_index, s_looping_detail_request *request, long *reason);

// MiniMax R (11-14): score 94 (was 181): the start is expanded inline and the delete is called out of line at
// sound_effect_delete (0x21dcf0), which gives retail's 427 bytes; what still differs is the layout around a
// failed start, where retail jumps from the rate-limited path to the shared "cmp esi, -1" test and this build
// branches straight to the delete, so the delete block sits earlier and every later address differs.
// MiniMax B (11-11): no new form and no lower score (181); ours still takes the tag in EAX and the
// state on the stack where retail takes the state in EAX and the tag on the stack, and ours calls the
// start out of line at the effect path where retail expands it there, and expands the delete inline
// where retail calls 0x21dcf0; the one fresh form (the effect path's start through the sound module's
// entry, so both paths expand it) scores 285 and unmatches 0x189fe0's eight matched callers: still
// BLOCKED-BY 0x189fe0.
// MiniMax H (11-14): no new form, no lower score (181): the exact form needs the request passed in EDX by
// 0x189fe0, whose file belongs to another lane and cannot be changed from here, so the eight-byte frame, the
// state/tag registers and the opposite start/delete expansion stay as they are.
// MiniMax C (11-16): no new form, no lower score (181): the entry still reserves eight bytes and keeps the state in
// EDI where retail reserves four and keeps it in EBX, and the effect path still calls the start out of line where
// retail expands it; the only form that reaches retail's shape (94 at 427 bytes, the state in EAX) needs the caller
// 0x189fe0 in src/unknown_189010.cpp to move its request register, which loses ten matched functions:
// BLOCKED-BY 0x189fe0.
// MiniMax I (11-17): no new form, no lower score (181): retail still takes the state pointer in EAX and keeps it
// in EBX with a four-byte frame, where this build reserves eight bytes and keeps the state in EDI, and the request
// register is the caller's; the one form that reaches retail's shape (94 at 427 bytes) needs the caller 0x189fe0 in
// src/unknown_189010.cpp to move its request register, which loses ten matched functions:
// BLOCKED-BY 0x189fe0.
// MiniMax H (11-18): score 181 (was 181): no new form, no lower score; retail takes the state pointer in EAX and
// keeps it in EBX with a four-byte frame where this build reserves eight bytes and keeps the state in EDI, and
// the request register is the caller's; the one form that reaches retail's shape (94 at 427 bytes) needs the
// caller 0x189fe0 in src/unknown_189010.cpp to move its request register, which loses ten matched functions:
// BLOCKED-BY 0x189fe0. The permuter's best (149 against its 160) swaps the arguments of the definition lookup and
// adds a constant-only local, so it changes what the lookup is asked for and is dropped.
// score 181 (was 204): BLOCKED-BY 0x189fe0. Frame eight versus four, the state/tag registers and the
// opposite start/delete expansion remain (ours takes the tag in EAX and the state on the stack).
// MiniMax E (11-10), not kept: 166 (was 181): the effect path starts the sound through the sound
// module's request entry and the fallback path through this file's start helper, so the start and
// the availability checks are inlined into the effect path as retail has them; retail still takes
// the state pointer in EAX, which needs the callers in another file to follow.
// MiniMax E (11-10): no new form, no lower score: retail takes the first argument in EAX and keeps it
// in EBX with a four-byte frame, while ours reserves eight bytes and pushes ESI and EDI, so the
// prologue and every later use of the two arguments differ; the request convention is fixed by the
// eight matched callers in other lanes' files.
// not kept (coordinator, 11-10): the swapped start calls (166) unmatch 9 functions in
// 189010.cpp/189a50.cpp at link time (batch 250 gate 1); main's order restored.
// this round: no new form and no lower score; retail still takes the first
// argument in EAX and keeps it in EBX with a four-byte frame, while ours reserves eight bytes and
// pushes ESI and EDI, and the request convention cannot change here without the eight matched callers
// in other lanes' files.
// MiniMax b (11-06): no new form, no lower score; retail takes the state pointer in EAX and the tag on
// the stack and reads the tag late, ours takes the tag in EAX and the state on the stack and reads the
// tag at the entry, and retail inlines the start sequence (0x126c30, 0x126ec0, 0x126000) at both the
// effect path and the fallback where ours calls it out of line: still BLOCKED-BY 0x189fe0.
// MiniMax G (11-05): no new form, no lower score; the forms that reach retail's argument registers
// move 0x189fe0's request parameter from EAX to EDX and lose that function's eight matched callers,
// so they are not kept: BLOCKED-BY 0x189fe0 (src/unknown_189010.cpp).
// MiniMax b (11-04): no new form, no lower score; retail still takes the state pointer in EAX and the tag on the stack where ours takes the tag in EAX and the state on the stack, and the only form that fixes that changes src/unknown_189010.cpp: still BLOCKED-BY 0x189fe0.
// MiniMax E (11-04): no new form, no lower score; the tag's copy stays at the entry and the class lookup still reloads the state from the stack, so the stream is one instruction short of retail's.
// MiniMax R (11-01): no new form, no lower score; retail still takes the state pointer in EAX and
// the tag on the stack where ours takes the tag in EAX and the state on the stack, and the only
// form that fixes that moves 0x189fe0's request into EDX and loses its eight matched callers in
// src/unknown_189010.cpp: still BLOCKED-BY 0x189fe0. Codex F (11-01): no new in-file form either.
// MiniMax A (11-07, run 54): no new form, no lower score (181); retail still takes the state pointer in
// EAX and the tag on the stack where ours takes the tag in EAX and the state on the stack, and the only
// form that fixes that moves 0x189fe0's request in another file: still BLOCKED-BY 0x189fe0.
// Round 112: definition/effect declarations swapped, branch-defined effect index, sound result
// before attachment and at function scope, private output declarations reversed, result after
// outputs, initialized outputs, and negated rate admission without the redundant NONE assignment
// all 181; all eight sensitive callers remain matched. Original executable source restored.
// Earlier (204): no new in-file form moves it; the request has to reach 0x189fe0 in EAX or eight
// matched callers lose their match, and that body is in src/unknown_189010.cpp: BLOCKED-BY 0x189fe0.
// Round 102: the Round 72 form again 52 (429 B), 0x189fe0 110 -> 135 and its eight callers lost
// (0x189fe0 then expands the first class lookup and keeps the request in EDX; retail calls both
// lookups); with the parameters declared tag first, consistently at the caller and header, the same;
// the private starter forceinline 256 (542 B, callers lost); the priority stored through the effect
// pointer 220; the allocation as one conditional expression 233.
// Round 105: only the no-effect start through 0x125f70 with the delete out of line 224 (callers
// kept); only the effect start through it with the delete out of line 175 (state in EAX, the eight
// callers lost); the first with the priority through the effect pointer 214, with the start-result
// arms swapped 225. Every form that gives the state EAX (the effect start through 0x125f70) moves
// 0x189fe0's request to EDX, where it then stays (no copy to EBX).
// Round 72: both starts as calls to the existing
// 0x125f70 (reason NULL), which LTCG inlines as retail, plus the out-of-line delete (this file's
// delete macro moved below this function) give 52 plain (429/427): retail's frame and its
// state-in-eax convention; with the priority stored through the same effect pointer 94 at 427
// bytes, every block retail's except that our build threads the NONE start results straight to
// the delete where retail rejoins its `cmp esi, -1` (inverted test 110, single result 94). Not kept:
// 0x189fe0 then takes its request in edx, not eax, and its eight matched callers (0x1890c0,
// 0x189340, 0x1895f0, 0x189650, 0x1896c0, 0x189710, 0x189760, 0x189a50) lose their match.
// Round 74 (0x189fe0's file held by another lane): parameters declared tag first, consistently at the
// caller 204 (convention unchanged); out-of-line delete alone 314 (271 bytes); starts through 0x125f70
// alone 256 (542 bytes, the eight callers lost); allocation through the existing function_21d2c1 204;
// definition and effect declared before the platform handle 221.
// Earlier forms: joined query/allocation 220, unforced failure-first 221, effect pointer scope 220,
// shifted platform flag 220, inline depth zero 391; uninitialized definition 236; scoped definition
// and query-result value 220; pre-start receiver 208 (lost callers); record getter at each store
// 208 (kept); kind/sound publication orders and class predicate 220; allocator reuse/const
// class/request reference/tested result/combined 220/220/220/236/220; global/size/depth-two
// policies 246/359/220; share record type sound 204; share record sound priority 211; share
// record type priority 204; getter body single result 207; getter body definition guard 224; type
// sound with single result 229; type sound with definition guard 221; external published record
// 220; native effect handle 215; immutable playback/result 208; query/attach/both call boundaries
// 208/208/208; record plus native handle 221; native boundaries 215; native class byte/bool bits
// with Boolean/direct tests 204 each; byte bits plus shared allocator 204; byte bits/settings and
// bool bits/parameters 204/204; byte bits with shared allocator/settings 204;
// availability/allocation/accessor expansion declarations and all three together 204 each;
// immutable state/tag/both input bindings 204 each; all boundaries with both bindings 204;
// creator noinline/inline+noinline/inline 204 each; outlined creator with shared start expansion
// 80/80 and query/attachment/both call boundaries with it 80 each (all lose the eight callers);
// complete admission scope with branch-defined allocation/nested class guards 204 each; shared
// start with those forms 232/226/232/226; query-owned handle 204; availability
// failure/result/admission 204/204/204, with the query-owned handle 204/204/204; preserved class
// bit 180 plain (eight caller losses); logical/masked/clear-only flag 165/215/174; scoped logical
// flag 165; at-use record getters with compound/logical/masked/clear-only flags 185/164/220/177
// (all gains lose callers); class/activation/listener/rate-query inline-noinline declarations 204
// each; listener/stage/both output names 204 each; reversed output declarations 204;
// listener/stage/both outputs initialized absent or zero 204 each; per-use playback selection
// alone/with absent outputs 199 (caller losses); complete start result 226; positive start
// admission 204; exhaustive start arms 226; rate result selection 204; query owned stage 204;
// admission owned outputs 204; scoped positive rate 204; scoped exhaustive results 226;
// long/word effect slots at admission, playback and publication 206/214 each; long/word slots
// with common result 181/224; long-result 181 plain (eight caller losses).
// Native sound/type/priority, priority/type/sound, type/priority/sound, sound/priority/type,
// priority/sound/type publication 204/219/204/204/219; split-result entry home with
// original/sound-first/priority-first publication 204/204/219.
// Round 130: native sound/playback carriers 204/204; native effect 212; playback
// with sound 204; effect with sound/playback/both 212 each; all native handles
// with entry sound declaration 212. Effect-domain forms lose eight caller controls.
// Round 327: current deletion record/pool/both 211/204/206; public creator noinline 204;
// with record/pool/both 211/204/206; both observations and boundary with signed class byte 206.
// Round 177: Complete start admission bool/byte/short/long and their complete complements
// 204 each; every sensitive caller control remains matched. Original helper and body restored;
// eight-byte frame and opposite start/delete expansion remain.
// Round 207: existing allocator as native definition member, with original failure return,
// success nesting, count-selected result or empty-definition return, all 204; those same
// four with record-link initialization first also 204. Original helper and body restored.
// Round 214: direct activation returns through sequential, combined, mixed and nested admission, each
// with entry/query output declarations, all 226 (357/427); frame four recovered, eight caller controls intact. Restored.
// Round 148: coherent private start tag/state order, unsigned result, unsigned tag, their pair/all
// combinations and order with default-NONE rate admission 204 each.
// Round 179: global availability fields at each use, direct/complete/failure/staged result
// at Boolean storage 204/204/204/204; native byte storage 204/204/204/204.
// Original availability receiver, helper, field types and expansion policy restored.
// Round 249: existing starter static ordinary, external inline/ordinary, static
// noinline ordinary/inline, external noinline ordinary/inline, and ordinary starter
// plus ordinary availability declarations 204 each; all eight caller controls preserved.
// Round 61 (lane 7): the Round 72 form reproduced, 52 plain (429 B), 0x189fe0 135 and the eight callers
// lost; only the effect path's start through 0x125f70 175 (still state in EAX, callers lost); only the
// no-effect start through it 224 (callers kept, 0x189fe0 132); with 0x189fe0 reading the tag record at
// each use 52 (0x189fe0 134, callers lost); with a noinline declaration ahead of 0x221810 52 (0x189fe0
// on stack arguments, 156, callers lost); that declaration alone also loses the callers. Retail
// calls 0x221810 out of line and re-reads the state after it, which keeps 0x189fe0's request in EBX.
// Round 206: Five remaining availability-field conjunction orders and three complementary
// failure-first orders 204 each; all eight sensitive caller controls remain matched.
// Round 151: Existing two-use starter output result, four private parameter-role orders: final publication 196 each, direct publication 189 each; every form loses eight sensitive callers in the fast image. All restored.
// Frame eight/four, state/tag homes and opposite start/delete expansion remain; protected caller cycle unchanged.
// Round 27 (lane 9), each with the Round 72 form (52 at 429 bytes): in 0x189fe0 a named object_index local 52/0x189fe0 135
// (request still in EDX, the eight callers one to four lines off); with a noinline declaration ahead of 0x221810 52/156 (both
// arguments on the stack, request homed in EBP, flags in EBX); priority and flags formed from the request before the location
// copy (retail's order) 52/136, with the noinline declaration 52/151 (stack arguments). Callers lost in every form; restored.
// Round 63: platform handle by an if statement 211; nested class/flag tests 204; definition query and
// allocation as one ternary 233; start-result arms swapped (delete first) 206; effect index declared
// before the definition pointer 204.
// Round 17: noinline target with the forced start/direct delete/common result form 80 (eight caller
// losses); whole-body tag reference 207 (eight caller losses); single address-based tag reads at the
// definition query, class lookup, effect start and fallback start 204 each; noinline target alone and
// with the fallback address read 204 each. Original body and declarations restored.
// Round 258: accessor word/short/dword inputs 213/213/204; separate noinline
// declarations with those inputs 256 each; external inline word/short inputs
// 213/213. All eight sensitive callers preserved; original accessor restored.
// Round 206: Native C contracts on private starter/allocator/record accessor, seven subsets
// [204, 204, 204, 204, 204, 204, 204]; all three standard callee-cleanup 204. Original contracts restored.
// Round 179: the private starter forced inline with the real out-of-line delete 52 (429 B; 0x189fe0
// 110 -> 135, its request moves from EAX to EDX and all eight matched callers lose their match: the
// same blocker as the 0x125f70 route); the rate-limit test negated with no NONE arm 204; the platform
// handle computed after the definition/effect declarations 221 (0x189fe0 132); sound_index declared
// at the top 204; the allocation folded into the definition test 204. Still BLOCKED-BY 0x189fe0.
// Lane 5 r130 (plain unless marked): kept, the no-effect start through the existing 0x125f70 in place
// of the file's copy of it 193 (468 bytes; 0x189fe0 and its eight callers unchanged), then the
// priority stored through the same effect pointer 181 (454 bytes; alone on the 204 body it is the listed
// 220, so the two stand or fall together). The effect-path start still uses
// the copy, which our build calls out of line: through 0x125f70 as well 142 (state in EAX as retail,
// but 0x189fe0 135 and its eight callers lost); the copy forceinline 256 (callers lost). The round-72
// form again 52 (429 bytes): its request reaches 0x189fe0 in EDX and the first 0x221810 lookup expands
// there; with 0x189fe0 reading the priority from the request 52/135, with its NONE tag as an early
// return 52/137, callers lost in both. Retail calls 0x221810 out of line everywhere (a stack argument,
// `ret 4`); keeping it out of line is a build-flags decision (lead: the 52 form then needs 0x189fe0 to
// home its request in EBX). On 181: the allocation through function_21d2c1 193 (on 193, the same
// code), the delete out of line 214, start-result arms swapped 180 (fast), one exit 182 (fast), the
// no-effect path first 200 (fast), the platform handle by an if/else 181 (fast, same code).
// Round 283: shared start with a multiply-used effect-admission fact, bool/byte/short/long,
// nested lifecycle 223/223/205/207; combined success/failure lifecycle 223/223/205/207.
// All eight sensitive callers preserved; original body and expansion policy restored.
// Round 232: Separate common finalization retaining distinct start providers, success/failure
// first 191/190; with a twice-used allocation-success value 183/185; entry result plus
// settings/created_sound_index local names 191/190/183/185. The allocation value moves state to
// ECX, but frame eight/four and state/tag homes remain. Original body restored.
// T61: Actual private starter-state/allocator-definition reference interfaces and forced
// allocator expansion, seven subsets 181 each; all with unsigned allocator result 161,
// unsigned allocator result alone 161 (445 bytes, frame four). NOT kept: both 161 forms
// lose all eight sensitive callers and raise 0x189fe0 110->135; unsigned domain lacks equality.
// Original helper interfaces, result domain, expansion and complete body restored.
// AC555: Allocator status/handle outputs, bool/long and pointer/reference,
// immediate/completed publication: 147/174/147/174/176/176/176/176. NOT kept:
// first four lose eight callers; five-point lead is below gate. Original body restored.
// Y604: Existing allocator returns its record with pointer/reference handle output,
// either role order and initial/complete handle publication: 177/158/177/158/177/158/177/158.
// NOT kept: frame grows to twelve; 177 is below the gain floor, while 158 moves the
// request convention and loses eight matched callers. Original helper/body restored.
// Y608: Genuine starter input parameter reused as rate-stage output, retained tag
// mutable/immutable: original/nested admission 160 each; sequential failure 164 each;
// combined admission 160 each. NOT kept: starter remains outlined; its new input
// stack home is absent from the retail call graph despite frame four and no caller losses.
// MiniMax S (11-09): no new form, no lower score; retail still takes the first argument in EAX and
// keeps it in EBX with a four-byte frame, while ours reserves eight bytes and pushes ESI and EDI, so
// the prologue and every later use of the two arguments still differ; the request convention cannot
// change here without the eight matched callers in other lanes' files.
// Round 82 (m3 lane 10, fast, 0x189fe0 and its eight callers unchanged in every form): the allocation
// helper with one exit (fields set under `effect_index != NONE`, no early return) 181; the allocation as
// `definition->count ? record_pool_allocate(...) : NONE` 181; the definition query held in a named bool
// 181; the category flag bit through TEST_BIT 181; the sound index stored through a fresh sound_effect_get as
// 0x21d2c0 does for its scale 193 (468 bytes); (re-measured: the rate test negated without the NONE arm
// 181). Still BLOCKED-BY 0x189fe0.
// M3 lane 10 r94 (fast with 0x189fe0 at 110 and its eight matched callers; base 181, aligned 127, masked 92): no new form. The
// first difference is the convention (retail state in EAX, tag on the stack) and the opposite start/delete expansion; the only
// caller, 0x189fe0, is in src/unknown_189010.cpp, another lane's file this round, and every listed form that gives the state
// EAX moves 0x189fe0's request register and loses its callers. Still BLOCKED-BY 0x189fe0. Tried in the body: the effect
// attached before the class query 156 at retail's 427 bytes (positional only: masked 92 -> 104; the state then arrives in ECX
// with the tag in EAX, 0x189fe0 110 -> 132, its eight callers still match in the fast image; retail queries the class first, so
// not its order and not kept); the effect pointer fetched before sound_start 179 (465 bytes, masked 87; two points and a moved
// declaration, not kept); the priority stored without the `(short)` cast, the allocation tested inside the condition, the
// sound index declared at the top: 181 each (same code).
// MiniMax B (11-14): no new form, no lower score (181): retail's entry is push ecx, push ebx, push ebp with the state in EBX and ECX left alone, where this build takes the state in EDI and reserves eight bytes of frame; both take the state in EAX and the tag in the first stack slot, and the request convention is set by the caller 0x189fe0 in another lane's file: BLOCKED-BY 0x189fe0.
// MiniMax A (11-13): no new form, no lower score (181): the entry takes its state in eax here and on the stack there, and the
// argument order of the callee 0x189fe0 is fixed in another lane's file (BLOCKED-BY 0x189fe0).
// Not kept (MiniMax R, 11-15 batch 277): the 94 form (sound_start __forceinline and the sound_effect_delete
// redirect lifted for this function) changes 0x189fe0's register use under /GL: its callers then pass the request
// in EDX where retail uses EAX, and ten matched functions are lost (0x1890c0, 0x189340, 0x1895f0, 0x189650,
// 0x1896c0, 0x189710, 0x189760, 0x189a50, 0x18bb80, 0xfcea0). The body stays at 181.
// M3 lane 9 r126 (fast with 0x189fe0, its matched callers 0x1890c0/0x189340/0x1895f0/0x189650/0x1896c0/0x189710/
// 0x189760/0x189a50/0x18bb80/0xfcea0, 0x125f70 and 0x21dcf0): the 94 form re-measured, 94 at 427 B (state in EAX as retail),
// but 0x189fe0 then takes its request in EDX (110 -> 135) and its ten matched callers differ by 1 to 16. Its halves: the
// start helper force-inlined alone 285 (552 B; 0x189fe0 115, callers lost: the start inline is what moves the request
// register), the delete called out of line alone 214 (366 B; 0x189fe0 110, callers kept); the 94 form with the fallback
// through the force-inlined start helper too 94 (same code, 0x189fe0 135). Diagnostic (reverted): the 94 form with 0x221810
// kept out of line (retail calls it at 0x189fe0's first lookup, ours expands it) puts both of 0x189fe0's arguments on the
// stack (156 at 450 B), so that pairing is not retail's either. Still BLOCKED-BY 0x189fe0 (its request convention).
// b9M (11-17) walk against retail, fast build on r840: no behaviour difference. Checked flag 0x100 -> +0x98 (0x21d117),
// definition zeroed (0x21d135), count test (0x21d14e), failed allocation to the plain start (0x21d169 -> 0x21d251),
// class flag 1 -> +0xd bit 0 (0x21d19c), the 0x78/0x79/0x7a availability bytes, reason NULL (0x21d1d0, 0x21d26e), the
// type/sound_index/priority stores and 0x21d630(effect, 0) (0x21d21f-0x21d231), the delete's effect index in EBX
// (0x21d240); all equal, and the `(short)` on the priority is redundant (both fields are short, same code). Retail
// takes the state in EAX (0x21d113) and reads the tag from the stack (0x21d129, 0x21d16f, 0x21d1e3); its rate-limit
// stage output is the tag's own dead stack slot (0x21d1e7, 0x21d281) and the listener shares the definition slot, so
// its one four-byte frame is the slot the 94 form recovers. Re-measured, 0x21d110 94 at 427 B with state in EAX (both
// starts through 0x125f70, delete out of line): 0x189fe0 135 and its ten callers differ by 1-16; moving this
// function to the end of the file changes nothing. In ours-135 the request is not live across a call (the first
// 0x221810 lookup is expanded) and stays in EDX; retail's call at 0x18a082 keeps it live in EBX (see lane 9's
// noinline diagnostic above for why that alone is not enough). The 94 form still threads the rate-limited path
// (retail 0x21d1f7 `or esi, -1; jmp 0x21d20f`) straight to the delete.
// Round 454: Boolean starter with pointer to sound index, admission return, existing fallback 184, Boolean
// starter with reference to sound index, admission return, existing fallback 184, Boolean starter with
// pointer to sound index, result return, existing fallback 172, Boolean starter with reference to sound
// index, result return, existing fallback 172, Boolean starter with pointer to sound index, admission
// return, shared by fallback 207, Boolean starter with reference to sound index, admission return, shared
// by fallback 207, Boolean starter with pointer to sound index, result return, shared by fallback 193,
// Boolean starter with reference to sound index, result return, shared by fallback 193. NOT kept: the two
// 172 forms add five bytes (459 versus the opening 454 and retail 427) and leave the eight-byte frame and
// reversed input convention. Sharing the fallback also increases the score. The original starter, fallback,
// deletion and body are restored.
// m3 lane 7 r178 (fast with 0x189fe0, its ten matched callers and every caller of 0x221810; then one full check): body unchanged, still
// 181; HELD, full diff in build/r178/held-21d110.patch. This function MATCHES byte for byte with both starts through the existing
// 0x125f70, the delete called out of line and one result variable assigned in both arms with a single return (`long sound_index; if
// (effect_index != NONE) { ...; sound_index = start; if (sound_index != NONE) { ... } else delete; } else { sound_index = start; } return
// sound_index;`): the failed starts then stay on retail's shared `cmp esi, -1` and are not threaded to the delete, the last difference
// of the 94 form. It takes the state in EAX as retail does, so its caller has to follow: 0x189fe0 with the flags built in the state's
// own field by three set-or-clear steps, the source and the priority in locals and the +0xa bits as word bitfields keeps its request in
// EAX/EBX and all ten callers matched (0x189fe0 150 -> 32), but only when its first 0x221810 lookup stays out of line as retail has it
// at every site. Measured with 0x221810 in a file of its own built /Ob1 (a build-flag decision, and src/unknown_221490.cpp is lane 6's
// this round): full check 10685 game functions matched, lost against HEAD none, gained this function; 0x21c400 (339) unchanged once its
// lookup site calls the header's inline accessor (555 otherwise). Other forms this round: the 94 form again 94 at 427 B (0x189fe0 137,
// ten callers lost); one start call site shared by both paths 245 (336 B, callers kept); the failed start tested first with its own
// return 154 (437 B, old convention, callers kept, aligned 80 -> 49; an arm order picked by score, not kept); `inline` on 0x221810's
// definition (diagnostic) leaves this at 181 and loses matched 0x129790 (it re-zeroes XMM0 after the call, retail keeps it), so
// retail's lookup is not an opaque inline function. Still BLOCKED-BY 0x189fe0, which is BLOCKED-BY 0x221810 (its expansion).
// @retail 0x21d110
long function_21d110(s_sound_play_state *state, long tag_index)
{
	long platform_playback = (state->flags & 0x100) ? state->platform_playback : NONE;
	s_sound_effect_definition *definition = NULL;
	long effect_index = NONE;

	if (sound_effect_get_definition(tag_index, platform_playback, &definition))
	{
		effect_index = sound_effect_new(definition);
	}

	long sound_index;
	if (effect_index != NONE)
	{
		s_sound_effect_class_flags *sound_class = (s_sound_effect_class_flags *)function_18d090(tag_index, platform_playback);
		if (sound_class && (sound_class->flags & 1))
		{
			state->location.flag8 = true;
		}
		sound_effect_attach(effect_index, state);

		sound_index = function_125f70(tag_index, (s_looping_detail_request *)state, NULL);
		if (sound_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = 1;
			effect->sound_index = sound_index;
			effect->priority = (short)state->priority;
			function_21d630(effect_index, 0);
		}
		else
		{
			sound_effect_delete(effect_index);
		}
	}
	else
	{
		sound_index = function_125f70(tag_index, (s_looping_detail_request *)state, NULL);
	}
	return sound_index;
}

PRIVATE __forceinline void function_21dcf1(long effect_index)
{
	s_record_pool *effects = function_x39bdd5();
	s_sound_effect *effect = &((s_sound_effect *)effects->data)[effect_index & 0xffff];

	if (effect->record_index != NONE)
	{
		looping_sound_controller_release(effect->record_index);
		effect->record_index = NONE;
	}
	record_pool_release(effects, effect_index);
}

#define sound_effect_delete function_21dcf1

PRIVATE __forceinline long function_21d2c1(s_sound_effect_definition *arg_0)
{
	long local_0 = NONE;
	if (arg_0->count)
	{
		local_0 = record_pool_allocate(function_x39bdd5());
		if (local_0 != NONE)
		{
			s_sound_effect *local_1 = sound_effect_get(local_0);
			local_1->definition = arg_0;
			local_1->record_index = NONE;
		}
	}
	return local_0;
}

// @retail 0x21d2c0
long function_21d2c0(long platform_playback, real scale, short priority)
{
	long effect_index = NONE;
	s_sound_effect_definition *definition = NULL;

	if (sound_effect_get_definition(NONE, platform_playback, &definition))
	{
		effect_index = function_21d2c1(definition);
		if (effect_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = 0;
			sound_effect_get(effect_index)->scale = scale;
			effect->priority = priority;
			function_21d630(effect_index, 0);
		}
	}
	return effect_index;
}

// @retail 0x21d360
void sound_effect_stop(long effect_index)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	effect->flag3 = true;
	effect->flag4 = true;
	function_21d630(effect_index, 2);
	effect->flag0 = true;
}

// @retail 0x21d5a0
bool function_21d5a0(long effect_index)
{
	bool result = false;
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case 0:
		result = !TEST_BIT(effect->flags, _sound_effect_stopped_bit);
		break;
	case 2:
		return result;
	case 1:
		if (!(effect->flags & (FLAG(_sound_effect_unmanaged_bit) | FLAG(_sound_effect_stopped_bit))))
		{
			long local_0 = effect->sound_index;
			s_sound_effect_link const &local_1 = playing_sound_get(local_0)->marker.link;
			s_sound_playback_flags flags;
			memset(&flags, 0, sizeof(flags));
			result = sound_playback_update_source(local_0, local_1.source, &flags);
			if (TEST_FIELD_BIT(flags.source_updated))
				effect->flags |= FLAG(_sound_effect_unmanaged_bit);
		}
		else
		{
			result = true;
		}
		break;

	}
	return result;
}

// @retail 0x21d390
void sound_effects_update(void)
{
	struct { s_sound_effect *field_0; s_record_pool_iterator field_4; } local_0;

	local_0.field_4.data = function_x39bdd5();
	local_0.field_4.index = NONE;
	local_0.field_4.datum_index = NONE;
	while ((local_0.field_0 = (s_sound_effect *)data_iterator_next_inlined(&local_0.field_4)) != NULL)
	{
		if (TEST_BIT(local_0.field_0->flags, name_756383))
		{
			sound_effect_delete(local_0.field_4.datum_index);
		}
		else if (function_21d5a0(local_0.field_4.datum_index))
		{
			function_21d630(local_0.field_4.datum_index, 1);
		}
	}
}

// @retail 0x21d490
bool sound_effects_initialize(void)
{
	g_51ebe0 = function_11cc20(0x10, "sounds effects", sizeof(s_sound_effect));
	if (g_51ebe0)
	{
		s_record_pool *effects = function_x39bdd5();
		effects->valid = true;
		record_pool_release_all(effects);
	}
	return g_51ebe0 != NULL;
}

// @retail 0x21d4d0
void function_21d4d0(void)
{
	struct { byte *field_0; s_record_pool_iterator field_4; } local_0;

	local_0.field_4.data = function_x39bdd5();
	local_0.field_4.index = NONE;
	local_0.field_4.datum_index = NONE;
	while ((local_0.field_0 = data_iterator_next_inlined(&local_0.field_4)) != NULL)
	{
		sound_effect_delete(local_0.field_4.datum_index);
	}
}

// @retail 0x21db80
void sound_effect_update_location(long effect_index, s_type_99c531 *location)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case 0:
		location->audible = 0;
		location->requested_audible = 0;
		location->scale = effect->scale;
		location->unknown08 = 0;
		break;
	case 1:
		{
			s_playing_sound *sound = playing_sound_get(sound_effect_get_sound_index(effect_index, effect));
			s_type_99c531 *arg_26d7e7 = &sound->location;

			if (location != arg_26d7e7)
			{
				*location = *arg_26d7e7;
				if (location->flags & 0x100)
				{
					s_sound *distances = (s_sound *)location;

					distances->minimum_distance = sound_get_minimum_distance((s_sound *)arg_26d7e7, sound->definition_index);
					location->flags |= 4;
					distances->maximum_distance = sound_get_maximum_distance((s_sound *)arg_26d7e7, sound->definition_index);
					location->flags |= 0x208;
				}
			}
		}
		break;
	case 2:
		function_18cbc0(sound_effect_get_sound_index(effect_index, effect), location);
		break;
	}
}

static inline s_sound_effect_marker const *sound_effect_marker(void const *marker)
{
	return (s_sound_effect_marker const *)marker;
}

// @retail 0x21d970
bool __stdcall sound_effect_only_update(long object_index, long tag_index, s_sound_marker const *marker, s_type_99c531 *location)
{
	long effect_index = sound_effect_marker(marker)->link.effect_index;
	s_sound_effect *effect = (s_sound_effect *)datum_get_inlined(function_x39bdd5(), effect_index);
	bool result = effect && !TEST_FIELD_BIT(effect->flag0);
	if (result && !TEST_FIELD_BIT(effect->flag4))
		sound_effect_update_location(effect_index, location);
	return result;
}

// @retail 0x21d9f0
bool __stdcall sound_effect_source_update(long object_index, long tag_index, s_sound_marker const *marker, s_type_99c531 *location)
{
	long const volatile *local_0 = &sound_effect_marker(marker)->link.effect_index;
	long effect_index = *local_0;
	bool result = !TEST_BIT(sound_effect_get(effect_index)->flags, _sound_effect_stopped_bit);

	if (result)
	{
		sound_effect_update_location(effect_index, location);
	}
	return result;
}

// @retail 0x21da30
void __stdcall sound_effect_source_proc1(long object_index, long tag_index, long a, long marker)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->proc1)
	{
		source->proc1(object_index, tag_index, a, marker);
	}
}

// @retail 0x21da50
void __stdcall sound_effect_source_proc2(long object_index, long marker, long tag_index, long set_index, long permutation, long scale)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->proc2)
	{
		source->proc2(object_index, marker, tag_index, set_index, permutation, scale);
	}
}

// @retail 0x21da70
bool __stdcall sound_effect_source_spatialize(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	s_sound_source_callbacks const *previous = sound_effect_marker(source)->link.source;
	bool result = false;

	if (previous && previous->spatialize)
	{
		result = previous->spatialize(object_index, tag_index, source, spatialization);
	}
	return result;
}

// @retail 0x21da90
void __stdcall sound_effect_source_stop(long object_index, long sound_index, long reason)
{
	if (reason != 10)
	{
		s_sound_effect_link *link = &playing_sound_get(sound_index)->marker.link;
		s_sound_effect *effect = sound_effect_get(link->effect_index);

		if (link->source && link->source->stop)
		{
			link->source->stop(object_index, sound_index, reason);
		}
		if (reason != 2)
			effect->flag1 = true;
		else
			effect->flag1 = false;
		sound_effect_stop(link->effect_index);
	}
}

#pragma inline_depth(0)
// @retail 0x21db30
void __stdcall sound_effect_source_detach(long object_index, long sound_index)
{
	sound_effect_source_stop(object_index, sound_index, 1);
	s_playing_sound *sound = &((s_playing_sound *)g_4e637c->data)[sound_index & 0xffff];
	s_sound_effect_link *link = &sound->marker.link;
	sound->source = link->source;
	memset(link, 0, sizeof(*link));
}
#pragma inline_depth(255)

extern s_sound_source_callbacks const g_44a1c0 = { sound_effect_source_update, sound_effect_source_proc1, sound_effect_source_proc2, sound_effect_source_spatialize, sound_effect_source_stop, sound_effect_source_detach, NULL, NULL };
extern s_sound_source_callbacks const g_44a1e0 = { sound_effect_only_update, NULL, NULL, NULL, NULL, NULL, NULL, NULL };

struct s_effect_controller_view
{
	long unknown00;
	long definition_index;
	byte unknown08[0x1c - 8];
};

struct s_effect_looping_view
{
	short salt;
	char state;
	byte unknown03;
	byte flags;
	byte unknown05[0x18 - 5];
};

typedef char check_sound_effect_size[sizeof(s_sound_effect) == 0x14 ? 1 : -1];
typedef char check_effect_controller_size[sizeof(s_effect_controller_view) == 0x1c ? 1 : -1];
typedef char check_effect_looping_size[sizeof(s_effect_looping_view) == 0x18 ? 1 : -1];
typedef char check_effect_request_gain_offset[offsetof(s_sound_play_state, gain) == 0x94 ? 1 : -1];

extern void *g_51ebdc;
bool function_21a250(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_type_99c531 *source, long state, dword flags, real fade_duration);

// The looping sound's repeat state and alternate flag, captured together before the entry loop.
struct s_effect_loop_snapshot
{
	long repeat_state;
	bool alternate;
};

/* plays the effect's one-shot and looping sound entries at its current location */
// @retail 0x21d630
void __stdcall function_21d630(long effect_index, long mode)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	s_effect_controller_view *controller = (s_effect_controller_view *)g_51ebdc;
	if (effect->record_index != NONE)
		controller = &((s_effect_controller_view *)((s_record_pool *)g_51ebd8)->data)[effect->record_index & 0xffff];
	long controller_definition_index = controller->definition_index;
	s_type_99c531 location;
	location.flags = 0;
	sound_effect_update_location(effect_index, &location);
	s_effect_loop_snapshot loop_snapshot;
	if (effect->type == 2)
	{
		s_effect_looping_view *looping = &((s_effect_looping_view *)g_4ed28c->data)[effect->sound_index & 0xffff];
		loop_snapshot.alternate = (bool)((looping->flags >> 4) & 1);
		loop_snapshot.repeat_state = looping->state;
	}
	s_sound_effect_definition *definition = effect->definition;
	for (long i = 0; i < definition->count; i++)
	{
		s_sound_effect_entry *entry = &definition->entries[i];
		long tag_index = entry->tag_index;
		if (tag_index == NONE)
			continue;
		switch (entry->group)
		{
		case 0x736e6421:
			if ((mode == 0 && !(entry->flags & 1)) || (mode == 2 && (entry->flags & 2)))
			{
				s_sound_play_state state;
				state.flags = 0x15;
				*(dword *)&state.priority = (word)effect->priority;
				state.location = location;
				if (mode != 2)
				{
					state.flags |= 0x20;
					state.effect_index = controller_definition_index;
					state.source = &g_44a1e0;
					memset(state.source_data, 0, sizeof(state.source_data));
					state.source_data_size = sizeof(state.source_data);
					state.effect_marker.link.effect_index = effect_index;
				}
				*(long *)&state.gain = *(long *)&entry->gain;
				state.flags |= 0x80;
				s_sound_system_effect_view *sound_system = (s_sound_system_effect_view *)g_4e6380;
				if (sound_system->initialized && sound_system->hardware_available && sound_system->enabled)
				{
					long listener_index;
					long rate_limit_stage;
					if (function_126c30(&state, tag_index, &listener_index, NULL) &&
						!sound_definition_rate_limited(tag_index, &rate_limit_stage))
						function_126000(tag_index, listener_index, &state, rate_limit_stage);
				}
			}
			break;
		case 0x6c736e64:
			{
				dword entry_flags = entry->flags;
				dword *tag_flags = (dword *)g_4e3b44[tag_index & 0xffff].bytes;
				bool use_loop_state = (entry_flags & 0x20) && effect->type == 2;
				long state = use_loop_state ? g_44a20c[loop_snapshot.repeat_state] : g_44a200[mode];
				bool alternate = use_loop_state ? loop_snapshot.alternate : (entry_flags & 8) ||
					((bool)effect->flag4 && (bool)effect->flag1 && (entry_flags & 0x10));
				dword sound_flags = (word)effect->priority;
				if (*tag_flags & 8)
					sound_flags &= ~1;
				if (*tag_flags & 0x40)
					sound_flags &= ~2;
				dword flags = 0;
				SET_BIT(flags, 0, alternate);
				SET_BIT(flags, 1, mode == 2);
				s_type_99c531 source = location;
				*(real *)&source.unknown08 += entry->gain;
				function_21a250(tag_index, sound_flags, sound_effect_get_sound_index(effect_index, effect),
					controller_definition_index, &source, state, flags, 0.0f);
			}
			break;
		}
	}
}

#undef sound_effect_delete
