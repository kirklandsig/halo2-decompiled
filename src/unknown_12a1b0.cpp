// @flags /O2 /Ob1 /arch:SSE /Gr
#include "pool_storage.h"
/* UNKNOWN_12A1B0.CPP: controllers and looping playback. */

#include "unknown_11c920.h"
#include "normalize3d.h"
#include "vector_angles.h"
#include "data_array.h"
#include "local_cameras.h"
#include "sound_sources.h"
#include "crc.h"
#include "unknown_218ac0.h"
#include "unknown_221810.h"
#include "unknown_21e230.h"
#include "unknown_124f90.h"
#include "vector_products.h"
#include "bit_vector.h"
#include <string.h>
#include <math.h>

class c_class_219e90
{
public:
	short salt;
	byte reference_count : 7;
	byte source_updated : 1;
	byte synch_count : 7;
	byte synch_playback : 1;
	long definition_index;
	dword field_8_4;
	real listener_values[4];

	void initialize(long definition_index, dword field_8_4, bool source_updated);
	void function_219f60(long count);
	void function_219ed0(s_type_99c531 const *source, bool source_updated);
	inline char function_xfd77ec(void) { return ++reference_count; }
};

struct s_type_5ef569
{
	short salt;
	short sound_class;
	long definition_index;
	long identifier;
	s_type_99c531 source;
	byte flags;
	byte playing_sound_count;
	byte state;
	byte update_phase;
	long controller_index;
	long detail_sound_times[12];
	byte track_storage[0xc4 - 0x88];
	real listener_gains[4];
};

/* These globals are owned by unknown_124f90.cpp. */
extern void *g_51ebd8;
extern void *g_51ebdc;
extern void *g_502110;

#define CONTROLLERS ((s_record_pool *)g_51ebd8)
#define LOOPING_SOUNDS ((s_record_pool *)g_502110)

struct s_looping_sound_system
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	byte unknown7b[4];
	byte source_update_phase : 1;
	byte unknown7f : 7;
	byte unknown80[4];
	long time;
	byte unknown88[0x1e0 - 0x88];
	real elapsed_time;
};

static inline bool looping_sound_system_available(void)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	return system->initialized && system->hardware_available && system->enabled;
}

static inline c_class_219e90 *controller_get(long index)
{
	c_class_219e90 *result = (c_class_219e90 *)g_51ebdc;
	if (index != NONE)
		result = (c_class_219e90 *)CONTROLLERS->data + (index & 0xffff);
	return result;
}

static inline long next_sound_datum(s_record_pool *data, long index)
{
	long start = index == NONE ? 0 : (index & 0xffff) + 1;
	return data_datum_index(data, function_16bc00(data, start));
}

// @retail 0x2198f0
c_class_219e90 *function_2198f0(long index)
{
	return controller_get(index);
}

// @retail 0x219910
c_class_219e90 *looping_sound_controller_try_and_get(long index)
{
	c_class_219e90 *result = (c_class_219e90 *)g_51ebdc;
	if (index != NONE)
		result = (c_class_219e90 *)datum_get_inlined(CONTROLLERS, index);
	return result;
}

// @retail 0x219960
long function_219960(long definition_index)
{
	long result = NONE;
	if (looping_sound_system_available() && definition_index != NONE)
	{
		s_record_pool *data = CONTROLLERS;
		for (result = next_sound_datum(data, NONE); result != NONE; result = next_sound_datum(data, result))
		{
			if (controller_get(result)->definition_index == definition_index)
				break;
		}
	}
	return result;
}

// @retail 0x219a30
long looping_sound_controller_find_and_reference(long definition_index)
{
	long result = NONE;
	if (looping_sound_system_available() && definition_index != NONE)
	{
		result = function_219960(definition_index);
		if (result != NONE)
			((c_class_219e90 *)CONTROLLERS->data)[result & 0xffff].function_xfd77ec();
	}
	return result;
}

// @retail 0x219c80
inline void looping_sound_controller_release(long index)
{
	if (index != NONE)
	{
		c_class_219e90 *controller = (c_class_219e90 *)CONTROLLERS->data + (index & 0xffff);
		if (--controller->reference_count == 0)
			record_pool_release(CONTROLLERS, index);
	}
}

// @retail 0x219cc0
void looping_sound_controllers_update(void)
{
	s_record_pool *data = CONTROLLERS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		c_class_219e90 *controller = controller_get(index);
		controller->field_8_4 = controller->field_8_4 * 1664525 + 1013904223;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
}

static inline void controller_initialize(c_class_219e90 *controller, long definition_index, dword field_8_4, bool source_updated)
{
	controller->definition_index = definition_index;
	controller->field_8_4 = field_8_4;
	controller->source_updated = !source_updated;
	controller->synch_count = 0;
	controller->synch_playback = true;
	memset(controller->listener_values, 0, sizeof(controller->listener_values));
}

// @retail 0x219e90
void c_class_219e90::initialize(long definition_index, dword field_8_4, bool source_updated)
{
	controller_initialize(this, definition_index, field_8_4, source_updated);
}

// @retail 0x219f60
void c_class_219e90::function_219f60(long count)
{
	if (definition_index != NONE)
		synch_count += count;
}

s_record_pool *function_11cc20(long maximum_count, const char *name, long size);

// @retail 0x21a0c0
bool function_21a0c0(void)
{
	g_502110 = function_11cc20(128, "looping sounds", sizeof(s_type_5ef569));
	if (g_502110)
	{
		LOOPING_SOUNDS->valid = true;
		record_pool_release_all(LOOPING_SOUNDS);
	}
	return g_502110 != NULL;
}

// @retail 0x21b070
void function_21b070(long index)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
	looping_sound_controller_release(sound->controller_index);
	record_pool_release(LOOPING_SOUNDS, index);
}

/* Dispose the looping sounds from the old map; retain the shared declaration. */
// @retail 0x21a1e0
void function_21a1e0(void)
{
	s_record_pool *data = LOOPING_SOUNDS;
	if (data)
	{
		s_record_pool_iterator iterator = { data, NONE, NONE };
		while (data_iterator_next_inlined(&iterator))
		{
			function_21b070(iterator.datum_index);
		}
	}
}

/* Existing helpers retain their upstream declarations. */
dword function_1462b0(void);
long players_first_active_local_player(void);
long function_14de10(long index);
real function_12a9d0(long listener_index, s_sound_position const *position);
void __stdcall function_21f430(long controller_index);


// @retail 0x219a90
long function_219a90(long definition_index)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	long result = NONE;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		result = function_219960(definition_index);
		if (result == NONE)
			result = record_pool_allocate(CONTROLLERS);
		if (result != NONE)
		{
			c_class_219e90 *controller = (c_class_219e90 *)g_51ebdc;
			if (result != NONE)
				controller = (c_class_219e90 *)CONTROLLERS->data + (result & 0xffff);
			if (controller->function_xfd77ec() == 1)
				controller->initialize(definition_index, function_1462b0(), system->source_update_phase);
		}
	}
	return result;
}

// @retail 0x219b40
bool looping_sound_controllers_initialize(void)
{
	g_51ebd8 = function_11cc20(64, "sound playback controllers", sizeof(c_class_219e90));
	byte *top = (byte *)(g_510804_pool_size + g_510800_pool_base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + sizeof(c_class_219e90);
	g_510804_pool_size += aligned_size;
	function_163ba0(&g_510808_pool_checksum, &aligned_size, sizeof(aligned_size));
	g_51ebdc = memory;
	if (g_51ebd8 && g_51ebdc)
	{
		CONTROLLERS->valid = true;
		record_pool_release_all(CONTROLLERS);
		byte phase = *((byte *)g_4e6380 + 0x7f);
		dword seed = function_1462b0();
		c_class_219e90 *controller = (c_class_219e90 *)g_51ebdc;
		controller->definition_index = NONE;
		controller->field_8_4 = seed;
		controller->source_updated = ~phase;
		controller->synch_count = 0;
		controller->synch_playback = true;
		memset(controller->listener_values, 0, sizeof(controller->listener_values));
	}
	return g_51ebd8 && g_51ebdc;
}

// @retail 0x219ed0
void c_class_219e90::function_219ed0(s_type_99c531 const *source, bool source_updated)
{
	if (definition_index != NONE && this->source_updated != source_updated)
	{
		if (source->audible == 1)
		{
			for (long index = players_first_active_local_player(); index != NONE; index = function_14de10(index))
				listener_values[index] = function_12a9d0(index, &source->spatial);
		}
		else
		{
			memset(listener_values, 0, sizeof(listener_values));
		}
		this->source_updated = source_updated;
	}
}

// @retail 0x219c30
void function_219c30(long definition_index, s_type_99c531 const *source)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		long index = function_219960(definition_index);
		if (index != NONE)
		{
			c_class_219e90 *controller = looping_sound_controller_try_and_get(index);
			if (controller)
				controller->function_219ed0(source, system->source_update_phase);
		}
	}
}

// @retail 0x219d90
void looping_sound_controllers_synchronize(bool initial_playback)
{
	long index = next_sound_datum(CONTROLLERS, NONE);
	while (index != NONE)
	{
		c_class_219e90 *controller = controller_get(index);
		if (initial_playback ? (controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0) :
			(!controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0))
		{
			function_21f430(index);
			if (!initial_playback)
				controller->synch_playback = true;
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(CONTROLLERS, data_next_absolute_index_inlined(CONTROLLERS, start));
	}
}

void function_11bed0(s_location *location, point3f const *point);

// score 77 (was 80): The frameless prologue saves the wrong index register. The spatial query expands and the loop carries an element pointer.
// Earlier at 80 (was 93): The frameless prologue saves the wrong index register. The spatial query expands and the loop carries an element pointer.
// Earlier measurement 80 (was 93): the location query 0x11bed0 is still expanded here where retail calls it out of line, and the
// walk keeps the element pointer where retail keeps a packed datum index; a pool local with the typed stride, the
// inlined next-used scan and a sign test on the slot index reaches 80 (222 bytes); no one-use local here.
// Earlier at 93 (was 93): Called location-query boundary and native datum/element homes remain; restore the complete opening executable body.
// Earlier measurement 93 (was 93): Called location-query boundary and native datum/element homes remain; restore the complete opening executable body.
// MiniMax G (11-20): no new form, no lower score (93): 0x11bed0 is still expanded here where retail calls it out of line.
// MiniMax H (11-19): no new form, no lower score (93): the location query 0x11bed0 is still expanded here where retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may not edit.
// MiniMax I (11-19): no new form, no lower score (93): the location query 0x11bed0 is still expanded here where retail calls it out of line, and its definition is in src/unknown_11bed0.cpp, which this lane may not edit; the one form that reaches 0 needs the redundant `&& data && sound` pointer tests, which the redundant-test ruling rejects. BLOCKED-BY 0x11bed0.
// MiniMax E (11-15): no new form, no lower score (93): the call boundaries agree with retail's except that 0x11bed0 is expanded here where retail calls it out of line, and its definition is in src/unknown_11bed0.cpp. BLOCKED-BY 0x11bed0.
// MiniMax D (11-15): no new form, no lower score (93): a hand-written index walk (the pool in a local, the datum
// index, the 0xd4 stride and data_next_absolute_index_inlined) was measured at 156 (277 bytes against retail's 217)
// and dropped: with the location query expanded here the walk is longer than retail's, and that helper's inline
// eligibility is decided in src/unknown_11bed0.cpp, which this lane may not edit.
// MiniMax E (11-16): no new form, no lower score (93): the location query 0x11bed0 is still expanded here where
// retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane
// may not edit, so the call boundary and the register homes that follow it stand. BLOCKED-BY 0x11bed0.
// MiniMax C (11-14): no new form, no lower score (93): the location query is still expanded here and the walk still keeps the iterator struct where retail keeps a packed datum index, so the call boundary and the register homes behind it stand; the callee's inline eligibility is fixed in another file.
// MiniMax H (11-12): no new form, no lower score (93); 0x11bed0 stays expanded in every form tried, so retail's call is not caused by our spelling of it.
// MiniMax A (11-11): no new form, no lower score (93); the location query (0x11bed0) is still expanded here while
// retail calls it out of line, and retail still packs the iterator handle as an index and a datum in one word and
// scans its bit vector in 32-bit words, where ours keeps the two in separate values; the call boundary and the
// helper's inline eligibility are fixed in src/unknown_11bed0.cpp, which this lane may not edit, so the body and
// the register homes that follow the call stand. BLOCKED-BY 0x11bed0.
// MiniMax C (11-09): no new form, no lower score (93); the location query is still expanded here and the packed datum walk is still missing.
// MiniMax S (11-06): no new form, no lower score: retail still packs the iterator handle as an index and a datum in one word and scans its bit vector in 32-bit words; ours keeps the two in separate values, and the location query's call boundary still differs (its owner is outside this lane).
// MiniMax E (11-11): no new form tried, no lower score (93): retail calls the location query 0x11bed0
// out of line while this build expands it, and retail packs the iterator handle as an index and a datum
// in one word and scans its bit vector in 32-bit words where ours keeps the two in separate values; the
// call boundary and the helper's inline eligibility are fixed in src/unknown_11bed0.cpp, which this lane
// may not edit, so the body stands. BLOCKED-BY 0x11bed0.
// Earlier at 93 (was 93): Called location-query boundary and native datum/element homes remain; restore the complete opening executable body.
// MiniMax S (11-06): no new form, no lower score: retail still packs the iterator handle as an index and a datum in one word and scans its bit vector in 32-bit words; ours keeps the two in separate values, and the location query's call boundary still differs (its owner is outside this lane).
// Round 28 (lane G): what still differs is the location call itself: retail calls 0x11bed0 out of
// line here and our build inlines it, and the datum and element register homes follow from that;
// the loop body is retail's otherwise. The only forms that keep the call out of line are the
// implied-test ones the 2026-10-30 ruling rejects, so the native-iterator body stands.
// Earlier: native iterator keeps the initial called scan and subsequent inline scan; location lookup still expands.
// Published pool per use 161; shared bitmap scan 161; plain for 161; reused absolute slot 161;
// shared next-datum advance 116; source receiver 160; bool datum iterator 134 (fast). Native iterator 93 fast/plain.
// Native iterator aggregate 93; datum-index receiver 83 (one-use call-result pointer; unmatched, restored);
// absolute-slot receiver 110; absolute slot/source receiver 110; aggregate/absolute slot 110;
// shared salted getter 117; native while 93; absolute-slot continue 110;
// returned-datum eligibility/native index 147; typed returned datum 147; typed datum/aggregate 147;
// returned-datum eligibility/shared getter 192. Location expansion and datum/element register ownership remain.
// Round 88: 0x219d90's datum walk with a pool local (`s_record_pool *data = LOOPING_SOUNDS;`,
// next_sound_datum first, then the inline scan) is retail's code once 0x11bed0 is called: it
// matches with 0x11bed0 kept out of line (161 while it is inlined); without the pool local 161;
// the called advance 98. BLOCKED-BY 0x1d48f0: with 0x11bed0 out of line, a caller that declares
// a 16-byte-aligned local itself (0x1d48f0's Havok locals) moves 0x14a280's bsp to the stack; an
// aligned local that comes from an inlined helper does not, and no other caller does.
// Native iterator source/spatial receivers 93/99; location-result workspace alone,
// with source or spatial receiver 118 each; eligibility continue with source, spatial
// or location workspace 93/99/118. Restored.
// Complete spatial/source/sound snapshots by assignment or memcpy 165/165/188/188/187/187; Boolean iterator
// plus spatial/source snapshot 121/139. Restored.
// Round 191: Point-only assignment/CRT/setter copies at eligibility scope 140/140/142; at loop scope 140/140/142.
// Round 191: Point-only assignment/CRT copies with a separate complete location output 159/159. No exact match; every single-use point copy restored.
// Round 166: retail calls 0x11bed0 here because its call site is cold: round 88's index walk with
// `if (sound->source.audible == 1 && data && sound)` (pointer tests implied by the reads before them, folded
// away; LTCG's static profile still counts them) is a byte match, not kept (implied tests). With `&& index != NONE`
// alone the full link still inlines (162); `&& index != NONE && data && sound` 49 (the NONE test stays);
// the advance through the real next-datum function 98.
// Lane 13 round 24: retail never inlines 0x11bed0 (41 callers); a diagnostic `#pragma auto_inline(off)` around its
// definition makes the index walk a byte match here but changes 0x11bed0's own convention and loses 0x125920, 0x14a280
// and 0x1e1500 (reverted; BLOCKED-BY 0x11bed0's inline eligibility). Both iterator steps inlined 93; index walk with a
// source pointer 160, with a spatial pointer in the arm 162; the audible test in a bool local 93; every step through
// the calling iterator 106 (0x11bed0 still inlined).
// Lane 5 round 113: diagnostic (reverted; build flags are the user's call): unknown_11bed0.cpp built /Ob1 (0x11bed0
// never inlined, as at all 41 retail call sites) with round 88's index walk: a byte match here, but 0x11bed0 19,
// 0x125920 11, 0x14a280 14, 0x1e1500 42, 0x1697c0 118, 0x17c0e0 149 (0x14a280's bsp moves to the stack, round 88's
// 0x1d48f0 cause). Aggregate-initialized iterator 93 (same code); source pointer on the native iterator 93 (same code);
// index walk 161 (confirmed). BLOCKED-BY 0x11bed0's inline eligibility.
// Round 142 (fast, control 93): the call in an inline helper taking the source 93, on the index walk 160; on the walk,
// switch on the source type with one or three cases 162/162; inline bool predicate, also through a bool local 161/161;
// inline getter returning the spatial pointer or NULL, ternary or if/else 163/163; `source && source->audible == 1` 162;
// `sound && ...` 161; `audible != 0 &&` and the same nested 167/167; `&& sound` 161; `&& data` 161; `&& sound && data` a byte match
// like round 166's order (implied tests, not kept); named location and position pointers both tested 56 at 217 bytes (not kept).
// One extra test never moves the call; two do. 0x11bed0 calling the existing 0x11be90 for its leaf half stays a byte match itself
// but leaves this at 93 (walk 160), so the size of 0x11bed0's source is not the cause; not kept.
// Round 111: location pointer, const position pointer, both pointers, and mutable position pointer 93 each;
// a pool local on the native iterator 93; the iterator's pool assigned last 93; guarded native do/while and
// its early-empty-return form 93 each. One-use receiver locals restored unmatched; the call still expands.
// MiniMax C (11-05): no new form, no lower score: the location call is still expanded here; the walk still
// keeps the iterator struct where retail keeps a packed datum index (that datum form is 127).
// Lane 13 round 66 (fast; aligned in brackets, control 93 [101]): index walk with a pool local and the existing
// datum_get_inlined 191 [76] (300 bytes); with a named source pointer 160 [51]; as a plain `for` with the advance in
// its header 161 [53]; on LOOPING_SOUNDS without a pool local 161 [53]; the native iterator as a `while` with the
// advance at the bottom 93 (same code). 0x11bed0 stays expanded in every form.
// Round 222 (m3 lane 3, fast): retail's walk is the real next-datum function (0x16bbc0) at both sites, inlined, with its
// 0x16bc00 call inlined only at the latch; our build keeps 0x16bbc0 out of line: both sites through record_pool_next_used as
// a `for` or a `while` 139/139 (155 bytes); it first and the inline latch 118 (249 bytes); next_sound_datum first and it at
// the latch 116 (179 bytes); the native iterator with both steps through record_pool_iterator_step 145 (151 bytes). 0x11bed0
// stays inlined in all five. Lead: 0x16bbc0 and 0x16bc00 sit in an /Ob1 file our LTCG never inlines from, 0x11bed0 in an
// /O2 file it always inlines from, the reverse of retail (build flags are the user's decision).
// Round 98 (m3 lane 16, fast; aligned count in brackets, control 93 [61]): an `inline` redeclaration of 0x11bed0 in this
// file 93 (same code, still expanded); the index walk through record_pool_next_used at both sites 139 [62] (155 bytes,
// confirmed), with a `__forceinline` or an `inline` redeclaration of it in this file 139/139 (it stays a call: a
// redeclaration here does not make another file's definition expandable); on the native iterator the audible test as
// a switch with a `case 1` and an empty default 99 [63] (233 bytes), the test and call in a `do { } while (false)`
// with a break 93 (same code). 0x11bed0 stays expanded in all six. BLOCKED-BY 0x11bed0's inline eligibility.
// MiniMax B (11-11): no new form, no lower score (93); the call to 0x11bed0 is still expanded here while retail
// keeps it out of line, and that callee is defined in src/unknown_11bed0.cpp; retail also packs the walk's index
// and its value into one register, where this build keeps the iterator struct.
// Round 113 (m3 lane 9, fast with 0x11bed0, 0x11be90, 0x14a280, 0x1d48f0, 0x125920, 0x1e1500, 0x1697c0, 0x17c0e0;
// src/unknown_11bed0.cpp was open this round, so callee forms): our build expands 0x11bed0 here and in 0x1d48f0, retail
// calls it from both. 0x11bed0 with NONE constants in its no-bsp branch 93; reading the stored leaf back 93; the no-bsp
// branch storing the leaf first 93; the leaf local declared first with a NONE default 93; an early return 93 (all the
// same code, 0x11bed0 still matched); its arms swapped 113 (0x11bed0 22); the cluster as a NONE default plus `if` 92
// (0x11bed0 25, 0x1697c0 591); one call of the existing 0x11be90 with a leaf ternary 90 (0x11bed0 35, 0x1697c0 575);
// the cluster read before the leaf store 93 (0x11bed0 14); the cluster/bsp stores chained 93 (0x11bed0 2). 0x11bed0
// stays expanded (227 bytes) in all ten, so its source spelling is not what makes retail call it.
// MiniMax G (11-13): no new form, no lower score (93): the location query is still expanded here while retail
// calls it out of line, and that callee's inline eligibility is fixed in another file, so the call boundary
// and the register homes that follow it stand. BLOCKED-BY 0x11bed0.
// Earlier at 93 (was 93): unchanged this round: the location query is still expanded here while retail calls it out of
// line, and that callee's inline eligibility is fixed in another file. BLOCKED-BY 0x11bed0.
// Earlier at 93 (was 93): unchanged this round: the location query 0x11bed0 is still expanded where retail calls it
// MiniMax H (11-14): no new form, no lower score (93): the location query 0x11bed0 is still expanded here while
// retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may
// not edit, so the call boundary and the register homes that follow it stand. BLOCKED-BY 0x11bed0.
// MiniMax E (11-17): no new form, no lower score (93): the location query 0x11bed0 is still expanded here where retail keeps it out of line, and its definition is in src/unknown_11bed0.cpp, which this lane may not edit (BLOCKED-BY 0x11bed0).
// Earlier at 93 (was 93; a second score line, merged in round 104): unchanged that round: the location query 0x11bed0 is still expanded where retail calls it
// out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may not edit.
// M3 lane 7 r161 (fast with 0x11bed0/0x11be90/0x14a280/0x1d48f0/0x125920/0x1e1500/0x1697c0/0x17c0e0/0x16bc00): round 88's
// index walk (0x21cf80's spelling) as a guarded do-while 161 (281 B), the same code as the while walk. 0x11bed0 is
// expanded only at our two hottest sites (here and 0x1d48f0); no unlisted caller or callee form found. BLOCKED-BY 0x11bed0.
// MiniMax S (11-14): no new form, no lower score (93): the location query 0x11bed0 is still expanded here while
// retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may
// not edit, so the call boundary and the register homes that follow it stand. BLOCKED-BY 0x11bed0.
// MiniMax I (11-16): no new form, no lower score (93): the location query 0x11bed0 is still expanded here while
// retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may
// not edit; the one form that scored lower (83) needs a one-use pointer to the call's result, a banned form.
// BLOCKED-BY 0x11bed0.
// MiniMax H (11-18), NOT kept (coordinator): a datum walk with a pool local reached 0 only with `&& data && sound`
// added to the audible test, pointer tests implied by the reads before them that steer LTCG to call 0x11bed0 out of
// line; the 10-30 redundant-test ruling rejects that form (as lane 3 r166's same match, 11-04). Body back at 93.
// MiniMax C (11-17): no new form, no lower score (93): the location query 0x11bed0 is still expanded here while retail calls it out of line, and its inline eligibility is fixed in src/unknown_11bed0.cpp, which this lane may not edit, so the call boundary and the register homes that follow it stand; the one form that scored lower (83) needs a one-use pointer to the call's result, a banned form. BLOCKED-BY 0x11bed0.
// M3 lane 2 r104 (fast with 0x11bed0/0x11be90/0x14a280/0x1d48f0/0x125920/0x1e1500/0x1697c0/0x17c0e0/0x16bc00/0x16bbc0,
// control 93; 0x11bed0 stays expanded in all nine): round 88's index walk re-measured 161 (281 B); on it the type test
// and the call inside a static inline helper taking the source 160, taking the sound 161, the same helper as a plain
// `inline` 160 (the decision is taken after the helper is expanded into the loop, so a helper does not make the site
// colder); that helper on the native iterator 93 (same code). One step site, `long index = NONE; while ((index =
// step(data, index)) != NONE)`: through next_sound_datum 88 (207 B: the scan is then a call at the latch too, a
// shorter body further from retail, aligned 101 as the control), through the real 0x16bbc0 139 (155 B, it stays a
// call), through an inline step with the inline scan 127 (258 B: the header is not duplicated, so retail's folded
// first step needs two sites); the real 0x16bbc0 for the first step with the inline scan at the latch 118 (249 B).
// BLOCKED-BY 0x11bed0's inline decision: with it out of line round 88's walk is retail's code.
// Skip ineligible entries before each update, update consecutive eligible runs,
// seek before entry and at the latch, or skip at entry and after updates:
// element cursor 206/215/227/225; salted datum cursor 311/318/353/355.
// NOT kept: the additional scan paths increase the score and leave the
// location query expanded. Original traversal restored.
// Shared bitmap latch 80, shared entry and latch or inlined entry 126/126,
// packed entry via pool or sound helper 97/118, sound helper with shared latch
// 118, and shared bitmap absolute while/for 88/90. NOT kept: the latch ties,
// and the other forms raise the score without restoring the location call.
// Absolute slot with signed or sentinel guard 88/90; sentinel guard with pool stride 92; element traversal with pool stride 78.
// Signed audible interval or separate low and high nibble tests on the typed cursor 83/81, salted cursor 164/167.
// NOT kept: the pool-stride form gains two points, and the spatial query still expands.
// M3 lane 6 r239 (fast with 0x11bed0, its other callers, 0x16bc00/0x16bbc0 and the walk siblings; control 80): the type
// test and the 0x11bed0 call in a new plain helper taking the source, on 0x219d90's walk, 89 (197 B: the walk becomes
// retail's handle loop, but this /Ob1 file keeps the helper out of line); that helper `static` 89; defined in the location
// query's /O2 file 160 (281 B: the link expands the helper and then 0x11bed0 at the loop site); `__forceinline` here 160;
// the /O2-file helper on the current body 80 (same code). Our link expands callees from /O2 files and never from /Ob1 ones,
// the reverse of retail for 0x11bed0 and 0x16bbc0. Still BLOCKED-BY 0x11bed0.
// M3 lane 3 r315 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, all MATCH; control 80): the first sound as the
// latch's conditional expression 80; the latch's sound set by an if 80; the call through a second name for the sound 80;
// the pool global used directly (no pool local) 80 (same code each); the latch through the called 0x16bc00 123 (170 B).
// The site is expanded one test level deeper than retail (the inliner's calibration, as for 0x25d740 at 0x261510): the
// spellings above leave its enclosing tests unchanged, and the forms that add tests are implied ones. Body unchanged.
// M3 lane 16 r197 (H2M_FAST with 0x11bed0, 0x11be90, 0x14a280, 0x1d48f0, 0x125920, 0x1e1500, 0x1697c0, 0x17c0e0,
// 0x16bc00, 0x16bbc0, 0x219d90 and 0x219cc0; control 80): retail passes 0x11bed0 its point in EDX and its location in
// ESI, a link-time register convention, so that function was generated at link time and only declined by the inliner.
// 0x219cc0's walk 161 (listed); a `for` through record_pool_next_used at both sites 139 (listed); diagnostics, reverted at
// once (a held form): that with `inline` on 0x16bbc0's definition 98 (236 B: 0x16bbc0 expands, 0x11bed0 still expanded),
// with `inline` on 0x16bc00 as well 161 (281 B); so retail's expansion of the next-datum function is not what keeps
// 0x11bed0 a call. The walk with each sound through datum_get_inlined 191 (300 B); the `for` with datum_get_inlined 100
// (194 B). Body unchanged. Still BLOCKED-BY 0x11bed0's inline decision.
// Advancing before the location query scored 94 with an absolute slot and 152 with a salted
// datum. Checking each occupied slot or skipping free slots scored 202 each. Both retain
// the location call at 93 bytes. Skipping gaps at the latch scored 93, scanning a cached
// or live bitmap word 125 or 107, and walking occupied runs 129. Testing the adjacent slot
// before scanning past a gap scored 90 with an absolute slot and 173 with a salted datum.
// M3 lane 8 r259 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90 and 0x125920, all MATCH; control 80): the walk driven by
// the index (`while (index >= 0)`, the sound formed in the body) 88 (197 B); the index as `short` 85 (226 B); a pointer
// to the sound's source for the audible test and both arguments 80 (same code); both index tests as `!= NONE` 83; a
// `for` over the index with the inline step as its increment 88 (197 B). 0x11bed0 stays expanded in all five. Still
// BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane 12 r213 (fast with 0x11bed0, 0x16bc00, 0x219d90 and 0x125920, all MATCH; control 80): on round 88's datum walk
// (161 re-measured) the source bound by reference for the test and both arguments 160; the sound bound by reference 161;
// the slot index named for the sound and the latch's start 161; the walk as a `for` with the latch in its header 161
// (281 B each, 0x11bed0 expanded); 0x125920's spelling of the walk (direct first scan, `sounds`/`sound_index`) 161.
// Diagnostics, reverted at once: one implied test in the audible condition 162, two
// a byte match, so the site still sits two frequency halvings colder in retail's link (a calibration, as for 0x25d740;
// the remaining body is retail's). Body unchanged. Still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 16 r216 (fast with 0x11bed0, 0x16bc00, 0x219d90 and 0x125920, all MATCH; control 80). The link's inline cost
// counts the conditional levels written around the call: on round 88's walk (161 re-measured, 0x11bed0 expanded) one
// more level that emits no code leaves it expanded (161) and two give a byte match; written as a guarded do-while (161,
// the guard counts as one level) one more level matches. So retail's site has two more written levels than the while
// walk, or one more than the guarded do-while (each `&&` term counts as a level: matched 0x125920 keeps the same call
// under an outer three-term test). Forms: the walk as a `for` 161; the audible test as a
// one-case switch 162; an `index != NONE` test inside the loop 163 (291 B: it emits a compare); the pool pointer
// tested after the first lookup around the while 161, around the whole walk 24 (217 B: the call stays out of line,
// but the test emits `test ebp, ebp`), in the guarded do-while's guard (`index != NONE && data`) 5 (217 B, the same
// emitted test; a lead, not kept: retail has no such test); the pool pointer or the sound pointer alone added to the
// audible test 161 each. Body unchanged. Still BLOCKED-BY 0x11bed0's inline decision: no natural second level found.
// M3 lane 4 r293 (fast with 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x125920 and 0x14a280, all MATCH; control 80):
// round 88's walk re-measured 161 (281 B); the single step site `while ((index = next_sound_datum(data, index)) !=
// NONE)` 88 (207 B: its latch scan becomes a call, 0x11bed0 is still expanded); a `for` with next_sound_datum at both
// sites 98 (236 B); an early return on the first index ahead of round 88's walk 161 (one level, same code); main's
// body with the first sound as the latch's ternary 80 (same code). 0x11bed0 stays expanded in all five. The matched
// sibling 0x125920 calls it under three more `&&` levels, and the keyword on 0x11bed0's definition (lane 13 r124)
// widens its expansion, so this is our link's inline threshold against retail's. Still BLOCKED-BY 0x11bed0.
// M3 lane 5 r277 (fast with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x1d48f0, 0x14a280, 0x11be90 and 0x219cc0;
// control 80): the walk in matched 0x219cc0's spelling (datum index, next_sound_datum first, the inline scan through
// data_datum_index at the latch with a start local) 161 (281 B); with a pointer to the sound's spatial part for both
// arguments 162; as a `for` with the latch in its header 138 (265 B); with the sound through datum_get_absolute_inlined
// 184 (297 B); main's walk as a `for` forming the next sound in its increment 80 (same code). 0x11bed0 is expanded in
// all five. Body unchanged.
// M3 lane 16 r225 (H2M_FAST; control 80): retail's walk in 0x21cf80's spelling (pool local, next_sound_datum, the
// `index == NONE ? 0 : ...` latch) 161 (281 B), and the same in the full link (plain check) 161: 0x11bed0 is still
// expanded there too; that walk as a `for` with the latch in its header and `continue` on a non-spatial source 161
// (same code); with the sound from a new inline accessor testing the index against NONE 151 (271 B: the test is
// emitted in the loop, 0x11bed0 still expanded); with 0x125920's query into a local location then copied into the
// sound 170 (286 B). Still BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane 3 r350 (H2M_FAST with 0x11bed0, 0x125920, 0x14a280, 0x1697c0, 0x1d48f0 and 0x1e1500, all MATCH in the
// control; control 80). 0x1d48f0 matches since r278 and calls 0x11bed0, so round 113's /Ob1 reading was re-measured:
// 0x11bed0 moved into its /Ob1 neighbour file (src/unknown_11bff0.cpp; retail calls it at all 46 sites) with round
// 88's walk is a byte match here (217 B), but 0x14a280 then takes its bsp on the stack (`ret 4`): 0x14a280 14,
// 0x11bed0 19, 0x125920 11, 0x1697c0 111, 0x1e1500 42 (not kept); the move with main's body 156 (137 B), same losses;
// the moved body placed after 0x11c010 the same as the first; moved into an /Ob1 /arch:SSE file the same. Diagnostics,
// reverted at once: the move with 0x1d48f0's call removed matches everything listed, and the cold-site form (implied
// tests) keeps 0x14a280 too, so a 0x11bed0 the link may never expand, called from 0x1d48f0's own aligned frame, is
// still what moves 0x14a280's bsp; 0x14a280's file built /Ob1 as well is worse (0x14a280 45). Matched 0x16f120
// keeps the same call out of line only under an inline-depth pragma, so our link expands 0x11bed0 at loop sites where
// retail never does. With 0x11bed0 in place, round 88's walk with its latch start written without the ternary
// (`(index & 0xffff) + 1`) 138 (265 B, 0x11bed0 expanded). BLOCKED-BY 0x1d48f0 on the /Ob1 route, BLOCKED-BY 0x11bed0's
// inline calibration otherwise. Body unchanged.
// Recovering the scan start from the current record after or before the location query scored 98/96 with the
// typed stride and 87/84 with the pool stride. Salted acquisition with those two strides scored 179/164.
// An end-of-pool cursor scored 122 with an absolute entry or 214 with a salted entry. Anchoring the traversal
// at the first occupied record scored 100/146 for absolute/salted acquisition. The query still expands.
// Lane AO r9 (fast with 0x11bed0, 0x125920, 0x14a280, 0x1697c0 and 0x1e1500, all MATCH; control 80). HELD lead, as a
// patch (an inline-depth pragma inside the body, not allowed): round 88's walk with the 0x11bed0 call between
// `#pragma inline_depth(0)` and `#pragma inline_depth()`, matched 0x16f120's form for the same callee, is a byte match
// here (217 B) with all five peers still MATCH; the same pragma around the whole function stops the walk's own
// helpers from expanding 178 (115 B), with main's body 201. Source forms: both pool tests against NONE 83; the latch
// test alone against NONE 80 (same code); 0x125920's spelling (the advance through 0x16bc00 at both ends) 98, the
// same through next_sound_datum in a `for` 98; round 88's walk as a `for` 161; with a named absolute index 161; the
// record through datum_get_inlined 191; the first scan written inline 126. Body unchanged.
// The shared set-bit iterator scored 79 from before word zero, 81 primed, 92 after the first absolute lookup
// and 169 refreshed from each salted handle. Clipped words scored 129, scan-selected words 215. Locating an
// isolated bit with the integer logarithm scored 123 across all words and 191 across selected words.
// NOT kept: the 79 form adds a 0x14-byte frame, calls the bit iterator and still expands the location query.
// Bounding visits by the live count scored 86. Acquiring the first slot from the allocated prefix scored 103,
// advancing within that prefix 77, and advancing directly through a dense pool 102. Singleton entry scored 103.
// Stopping at the last allocated slot scored 78 with an absolute index or 138 with a salted handle. A checked
// absolute lookup across the allocated span scored 230 and kept the location call. Salted prefix advance scored
// 148. NOT kept: the three-point prefix gain still expands the query and reads allocator metadata at the latch.
// M3 lane 8 r275 (H2M_FAST with 0x11bed0, 0x11be90, 0x11be50, 0x14a280, 0x1d48f0, 0x125920, 0x1697c0, 0x1e1500,
// 0x16f120, 0x16bbc0, 0x16bc00, 0x16bb70, 0x219cc0, 0x219d90, 0x21cf80, 0x11bff0, 0x11c010 and 0x17c0e0, all MATCH in
// the control; control 80). New cause tried: retail expands the next-datum function 0x16bbc0 at both sites of this
// walk (and 0x16bc00 at the latch), which our link cannot do out of their /Ob1 file. Diagnostics, reverted at once:
// 0x16bbc0 and 0x16bc00 moved into the /O2 file beside them (the one that already holds 0x16b5d0 for the same
// reason) with the walk as a plain `for` through record_pool_next_used at both sites 161 (281 B: the link expands
// both and the scan at the latch, the same code as round 88's walk, and still expands 0x11bed0; every listed peer
// MATCH); only 0x16bbc0 moved 98 (236 B); both moved with main's body 126 (254 B); both moved with round 88's walk
// 161. So the link-time expansion of the next-datum function does not use up what makes retail call 0x11bed0.
// Both moves together (0x11bed0 in its /Ob1 neighbour file, the two next-datum functions in the /O2 file) with the
// plain `for` walk are a byte match here (217 B) from the natural source, with r350's losses (0x14a280 14, 0x11bed0
// 19, 0x125920 11, 0x1697c0 111, 0x1e1500 42, 0x17c0e0 137); r350's move re-measured the same. 0x11bed0 moved
// instead into its aligned caller's own /Ob1 file, or into an /Ob1 file that sorts early, the same match and the
// same losses, so which /Ob1 file holds it does not matter. 0x1d48f0's body inside an inline helper (0x1d48f0 then a
// 63-byte call of it) or inside an always-expanded helper (0x1d48f0 still a byte match) with the move: the same
// losses, so an aligned frame that comes from an expanded helper moves 0x14a280's first parameter to the stack as
// well when the helper holds the 0x11bed0 call. 0x14a280's own register colouring is identical with and without the
// move (its first parameter is coloured ECX either way); only where the parameter arrives changes. Body unchanged.
// Still BLOCKED-BY 0x1d48f0 on the /Ob1 route and BLOCKED-BY 0x11bed0's inline decision otherwise.
// M3 lane GB r65 (14 untried compiled fast trials + 1 diagnostic with 0x11bed0, 0x16bc00, 0x219d90, 0x125920,
// 0x219cc0, 0x21cf80, 0x14a280, 0x1d48f0, 0x1697c0 and 0x1e1500, all MATCH; control 80 at 222/217 B; body unchanged):
// on round 88's walk, `audible > 0 && audible < 2` 167, masked byte `mode > 0 && mode < 2` / `mode >= 1 && mode <= 1`
// 161/161, 4-case switch 162, `if (audible == 0) {} else if (audible == 1)` 167, `if (audible != 1) ; else` 161, and
// `#pragma inline_depth(1)` around the function with 0x125920's first-step spelling (diagnostic) 161 (0x11bed0 still
// expands in all); guarded do-while + `if (audible == 0) {} else if (audible == 1)` 54 (217/217 B, al 9: 0x11bed0 stays
// a call, but emits the extra `test cl, cl; je`; not kept: hand-inverted loop and extra branch) and guarded do-while +
// `mode > 0 && mode < 2` 64 (217/217 B, al 15: extra `jbe`/`jae`). On the 80 body: guarded do-while 80, hoisted pool
// base pointer 85, base-pointer index loop 86, `short index` with sound pointer 85, local `s_location` copy 104, and
// `loc`/`pos` pointers 80 (0x11bed0 still expands in all). Still BLOCKED-BY 0x11bed0 / 0x1d48f0.
// Lane AO r12 (fast with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280 and 0x1d48f0, all MATCH; control 80; body
// unchanged): round 88's walk re-measured 161 (281 B), with the handle `dword` 161, as a `for` with an empty increment
// 161; that walk with the latch start written without the ternary 138 (265 B); with the sound as `&base[(word)index]`
// 149 (270 B); main's body with `while (sound)` 80, with a named location pointer in the arm 80, as a `for` forming the
// next sound in its increment 80 (all the same code). 0x11bed0 stays expanded in all eight. Still BLOCKED-BY 0x11bed0.
// M3 lane 12 r231 (fast screen with 0x11bed0, 0x125920, 0x14a280, 0x1d48f0 and 0x18bb80, all MATCH each run; control 80).
// New cause tried: lane 6 r239's helper sat in 0x11bed0's own /O2 file, where the compiler expands 0x11bed0 into it
// before the link decides; here the audible test and the call went into a plain helper taking the source, defined in
// another /O2 file of sound code (diagnostic, removed), so only the link could expand it. On round 88's walk 160 (281 B:
// the link expands the helper and then 0x11bed0 in the loop); the helper's test as an early return 160; round 88's walk
// as a guarded do-while with the helper 160, with the early-return helper 160; main's walk with the helper 80 (same code).
// So the helper adds no level: the link takes its decision after the helper is expanded into the loop, at the loop
// site's frequency. Matched 0x125920 keeps the same call out of line under three more `&&` levels, and matched 0x16f120
// (a `for` and an `if`) needs an inline-depth pragma: our link expands 0x11bed0 at least two levels deeper than retail.
// Body unchanged. Still BLOCKED-BY 0x11bed0's inline calibration.
// M3 lane 7 r273 (fast screen with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280, 0x1d48f0, 0x21cf80, 0x219cc0 and
// 0x21a1e0, all MATCH; control 80). The matched 0x21dde0, called beside this function from 0x125920 under the same
// tests, has 0x11bed0 expanded in retail too, with its call unconditional in the loop; here retail keeps the call under
// the one audible test, so retail's site is colder than ours by what two implied tests supply. Forms: main's walk under
// `if (data)` (0x21a1e0's pool test) 100 (238 B); round 88's walk under it 164 (281 B); 0x21a1e0's own shape (the pool
// test, the native iterator, `while ((sound = ...) != NULL)`) 97 (198 B), the same without the pool test 107 (187 B);
// the first sound picked by if/else with no NULL initialiser 80 (same code). 0x11bed0 stays expanded in all five.
// Still BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane 1 r212 (fast screen with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280 and 0x1d48f0, all MATCH each run;
// control 80 at 222 B, aligned 98, register-masked 65). On main's walk: the latch through the file's do-while scan
// helper data_find_index 80 and the latch's `index + 1` as a separate `index++` 80 (same code each); the sound as
// `data->data + (word)index` at both sites 84 (225 B); the sound through datum_get_absolute_inlined at both sites 131
// (256 B), at the latch only 106 (240 B). 0x11bed0 stays expanded in all five. Still BLOCKED-BY 0x11bed0's inline
// decision. Body unchanged.
// M3 lane 8 r282 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280 and 0x1d48f0, all MATCH; control
// 80). On round 88's walk (161 re-measured): the sound declared before the loop and assigned in it 161, the same
// with a NULL initialiser 161; the latch through the file's do-while scan data_find_index 161; the latch start
// declared ahead of the loop 161 (all four the same code); the latch computed ahead of the location update 172
// (290 B). 0x11bed0 stays expanded in all five. Reading: retail expands 0x11bed0 at matched 0x21dde0's
// unconditional loop site and calls it here under one test; ours expands under one test and calls at 0x125920
// (three more tests) and in 0x1d48f0's loop (after four early `continue` tests): the same calibration. Still
// BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane 13 r205 (H2M_FAST with 0x11bed0, 0x14a280, 0x1d48f0, 0x125920 and 0x1e1500; control 80). Round 88's walk
// with 0x11bed0 moved into its /Ob1 neighbour file re-measured: a byte match here, with 0x14a280 14, 0x11bed0 19,
// 0x125920 11, 0x1697c0 111, 0x17c0e0 137 and 0x1e1500 42; with only 0x14a280 and 0x11bed0 in the reduced image both
// match. Diagnostics on that move, reverted at once: 0x1d48f0 without its floating-point control-word calls, with its
// 0x11bed0 call after its loop, or at its entry, and 0x14a280 moved into an /Ob1 /arch:SSE file, all give the same
// losses; with 0x1d48f0's call removed and a 16-byte-aligned local around the call here instead the same flip
// appears, and with no aligned caller at all everything listed matches. So an aligned-frame caller of an /Ob1
// 0x11bed0 is the whole trigger, while the implied-test form (0x11bed0 left expandable and called everywhere) keeps
// 0x14a280 with 0x1d48f0's call: retail's 0x11bed0 was most likely expandable with every site rated as a call.
// Body unchanged. Still BLOCKED-BY 0x11bed0's inline decision (this site two written levels short).
// M3 lane GA r83 (25 untried compiled fast source trials + 2 diagnostics with 0x11bed0, 0x16bc00, 0x16bbc0,
// 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280 and 0x1d48f0 all MATCH; control 80 at 222/217 B,
// +0x1; body unchanged): on round 88's walk, conditional operator `?:` call on while / guarded do-while 161 / 161,
// early `if (index == NONE) return;` + do-while 161, 3/4/8-case empty switches on guarded do-while and 8/16-case
// empty switches on while all 162 (282 B), empty `if (audible != 1) {} else` on guarded do-while 161, `(long)audible`
// on guarded do-while 161, no `start` local on guarded do-while 161, `bool` predicate on guarded do-while 161,
// guarded do-while with latch in `while (...)` condition (plain / `continue`) 161 / 161, `for` + switch `continue`
// 162, inline latch helper on `for` / guarded do-while 161 / 161, single-step ternary `while` 167 (289 B), direct
// indexing without `sound` local on while / guarded do-while / direct `LOOPING_SOUNDS` macro all 151 (281 B), `sound`
// local inside `if` only 160 (281 B); on main's walk, guarded index do-while (with `data_next_absolute_index_inlined`
// or `data_find_index`) 88 (197 B), advance-first `continue` while 104 (241 B). Diagnostics (reverted): 4-way
// non-empty switch duplicating the latch 518 (569 B, 0x11bed0 still expanded) and `#pragma auto_inline(off)` around
// this function 161 (281 B, 0x11bed0 still expanded). Still BLOCKED-BY 0x11bed0 / 0x1d48f0 (note for those owners:
// lane 8 r275's helper test kept 0x1d48f0's 0x11bed0 call inside the marked aligned-local helper, whereas 0x279410's
// pattern keeps aligned locals in inline helpers that do not hold the ebx-callee call).
// M3 lane 16 r243 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x219cc0,
// all MATCH; control 80 at 222 B, aligned 98, register-masked 65; round 88's walk 161 at 281 B, aligned 53).
// New cause tried, how the link rates the loop: round 88's walk as a goto-built loop under an `if`, as `for (;;)`
// with its NONE test and `break` ahead of the call, and as `while (true)` with an early `return` 161 each (the same
// code as the `while`), so the loop weight follows the flow graph and an exit test ahead of the site inside the
// loop takes no level off; none kept.
// The sibling 0x21dde0 settles what retail's 0x11bed0 is. Its location block was a hand-written copy; written as
// the call `function_11bed0(&local_0->location, &local_0->position)` it scored 7 against the old spelling of
// 0x11bed0 and 1 with 0x11bed0's else arm through 0x11be90. With 0x11bed0 in that block's own order (the NONE arm
// stores the leaf then the cluster, the other arm the leaf and the cluster by a conditional, one bsp store after
// the join) 0x11bed0 keeps its 86 bytes and the call form of 0x21dde0 is a byte match. KEPT in 0x11bed0 and
// 0x21dde0, both still MATCH; all 59 callers of 0x11bed0 screened in three reduced images and no other count
// moved. So retail's 0x11bed0 can be expanded: retail expands it at 0x21dde0's unconditional loop site and calls it
// here under one test in a loop. Our link expands it here, still expands it one site level colder (a guarded
// do-while, 148) and calls it two levels colder (lane GB r65's guarded do-while with an else-if arm, 54 at 217 B,
// aligned 9, re-measured). The link's inline limit for this callee is two site levels more generous than
// retail's: a build calibration, not a source form.
// The new 0x11bed0 changes the expansion here: main's body 85 (208 B, aligned 86). KEPT with the two slot tests
// written `index != NONE`, the value 0x16bc00 and the scan return: 77 (217 B, aligned 79, register-masked 62;
// the same tests against the old 0x11bed0 83). Other forms on the new 0x11bed0: round 88's walk 148 (271 B,
// aligned 53, 0x11bed0 expanded), its latch start without the ternary 121, the called advance 128, `if (data)`
// around main's walk 79 and with the NONE tests 81, the native iterator 96, a guarded index do-while 103, an
// index `while` with the sound formed inside 100, the latch through data_find_index 85 and with the NONE tests
// 77, the first sound by if/else or by a conditional 77, `while (sound)` 77.
// Diagnostic, reverted at once: 0x11bed0 kept out of line by a noinline declaration with round 88's walk is a
// byte match here, with 0x14a280 14, 0x11bed0 19, 0x125920 11, 0x1697c0 111, 0x17c0e0 137, 0x1e1500 42 as on the
// /Ob1 route, and 0x21dde0 137 (it needs the expansion).
// First difference +0x1: ours saves one register and loads the pool into EBX where retail saves EBX and EBP and
// keeps the pool in EBP; ours expands 0x11bed0 and carries an element pointer. Still BLOCKED-BY 0x11bed0's inline
// decision (the link's calibration); round 88's walk is the body to restore once the link calls 0x11bed0 here.
// M3 lane 8 r288 (fast screen with 0x11bed0 and 0x219cc0, both MATCH; control 77). Diagnostic: the whole walk written
// twice in a row expands 0x11bed0 at both sites (430 B), so no per-caller size budget keeps retail's call out of line.
// Forms: round 88's walk 148 (271 B); that with 0x125920's spelling of the call (an `s_location` local passed by
// address, then copied into the sound) 170 (287 B, still expanded); a `for` through next_sound_datum at both sites with
// `if (audible != 1) continue;` 86 (231 B); a guarded do-while through next_sound_datum at the latch 86 (same code); a
// `for` with the inline scan in its increment and the `continue` test 148. Body unchanged.
// M3 lane 14 r208 (fast screens with 0x11bed0, 0x21dde0, 0x16f120, 0x125920, 0x14a280 and 0x1d48f0; control 77). New
// cause: 0x11bed0's own source form (its inline cost here), measured with round 88's walk (148, 271 B, expanded).
// 0x11bed0 with leaf and cluster locals stored once after the test 159 (286 B, still expanded; 0x11bed0 48, 0x125920
// 166, 0x1d48f0 449); with the bsp index read once into a `short` local 148 (0x11bed0 5, 0x21dde0 6); with the
// cluster read through named leaf and view pointers in an if/else 145 (0x11bed0 23); the first two together 159;
// named view and leaf pointers with a bsp local 159, without the bsp local 159 (all expanded). Diagnostic: the same
// with a local copy of the point as well keeps the call OUT of line here (43 at 217 B, masked 6) but changes 0x11bed0
// (49) and its callers. So named locals add nothing to 0x11bed0's inline cost; only real code does. Body unchanged.
// M3 lane 6 r300 (fast screens with 0x11bed0, 0x11be90, 0x21dde0, 0x125920, 0x14a280, 0x16f120 and 0x1d48f0; control
// 77, round 88's walk 148 at 271 B, all listed MATCH). New cause tried: 0x11bed0's inline cost through its sibling
// 0x11be90 (the else arm written as the call `function_11be90(location, <leaf query>)`, which retail's arm mirrors):
// 160 (281 B, still expanded; 0x21dde0 1); the whole body as that call with the leaf NONE when the bsp index is NONE
// 132 (269 B, still expanded; 0x11bed0 35, 0x21dde0 39); the arms in positive order 159 (0x11bed0 20, 0x21dde0 17);
// the NONE arm as an early return 160 (0x21dde0 1); the leaf stored first and read back through the location for the
// cluster 148 (same code, 0x11bed0 and 0x21dde0 MATCH). Expanded in every form, so neither the extra inlined level nor
// the forwarded reads add cost here. Body unchanged; still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane GD r34 (11 untried source trials + 1 diagnostic across 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x125920, 0x21dde0 and 0x21a250=495, all matched peers MATCH each run; control 77 at 217/217 B, +0x1, al=79, mk=52):
// on HEAD (77): `source` ptr local 77 (same code), raw `audible` mask 77 (same code), direct `LOOPING_SOUNDS` macro 77
// (same code), local `s_location` copy 96 (234 B, expanded), `if (data->valid)` guard 82 (222 B), iterator-next
// calling + inlined 93 (227 B). On round 88's walk (148, 271 B, expanded): `for` + `data_find_index` 148 (271 B, al=53),
// `data_datum_get_inlined` 182 (297 B, expanded), `if (data->valid)` 163 (281 B, expanded), `if (data->actual_count > 0)`
// 163 (281 B, expanded), `if (data->valid && data->actual_count > 0)` 98 (233 B, al=12, mk=10: 2 outer branch levels push
// 0x11bed0 OUT of line and match every instruction from `call 0x16bc00` to `ret` verbatim, confirming the 2-level inline
// threshold calibration). Diagnostic `#pragma optimize("s", on)` (reverted) 187 (107 B, 4 calls: also un-inlines the loop
// advance). Body unchanged; still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 15 r207 (fast screen with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280, 0x1d48f0, 0x21cf80, 0x219cc0 and
// 0x21dde0, all MATCH; control 77). New cause tried: whether a release-assert `__assume` on a dereferenced pointer counts
// as one of the two conditional levels the link needs before it keeps 0x11bed0 out of line. On 0x21cf80's spelling of
// the walk (148, 271 B, expanded): `__assume(sound != NULL)` 148; with `__assume(data != NULL)` after the pool load 148;
// both inside the loop 148; as a guarded do-while with the sound assume 148 (still expanded); main's body with the pool
// assume in the loop 77 (same code). An assume adds no level. Body unchanged; still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 8 r294 (fast with 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0 and
// 0x21dde0, all MATCH each run; control 77, round 88's walk 148 at 271 B). New cause tried: a sound getter in the shape
// of this file's controller getter (a NONE test inside, implied by the loop's own test) as the levels retail's site is
// short of. On round 88's walk: the getter with an if, the sound tested only for audible 146 (267 B); with `sound &&`
// ahead of the audible test 143 (267 B); the getter as a conditional expression with that test 143; the getter with
// the first datum through data_datum_index on the called scan 146; on this body the getter at both sound sites 98
// (234 B). 0x11bed0 stays expanded in all five: tests implied only by a value range (the index's NONE test) are not the
// levels the implied-dereference tests give. Body unchanged.
// M3 lane GB r101 (15 untried compiled fast source trials + 1 diagnostic with 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90,
// 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 all MATCH each run; control 77 at 217/217 B,
// +0x1; body unchanged): on round 88's walk (148, 271 B, expanded), raw byte audible mask 148, `(audible - 1) == 0` 161,
// `(audible ^ 1) == 0` 148, `!(audible != 1)` 148, bit-partition `(audible & 1) && !(audible & 0xe)` 162 (reversed 166),
// hoisted `spatial` pointer before `if` 136 (265 B, mk 21), hoisted `data->data` base pointer 166, inline `thiscall`
// member method 148, and existing `index_to_datum_index` at both/latch/entry 100/125/122 all still expand 0x11bed0;
// guarded do-while + bit-partition 66 (218/217 B, al 15, mk 8: pushes 0x11bed0 out of line with verbatim tail, NOT kept:
// hand-inverted loop and split bit tests). On HEAD 77: pool-stride `data->size * index` 86 (207 B) and guarded sound-ptr
// do-while 83 (206 B) still expand 0x11bed0. Diagnostic (reverted): `#pragma inline_depth(1)` around 0x21a100 with
// 0x11bed0 at depth 2 inside an inline member method 148 (271 B: front-end expands the member before LTCG checks depth
// 1). Still BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane GA r107 (14 untried compiled fast source trials + 1 diagnostic with 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90,
// 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 all MATCH except dword audible; control 77
// at 217/217 B, +0x1; body and header restored): on round 88's datum walk (148, 271 B, 0x11bed0 expanded), unsigned
// `byte audible : 4` in header 148 (on HEAD 77), `dword` bitfield 148 (breaks 0x21cc60 MATCH -> 169), C++ datum
// iterator class `begin/valid/datum/next` 148 and single-`next()` class 173 (295 B), `s_type_99c531::update_location`
// inline method 160 (281 B, al 48), `spatial` ptr inside `if` 136 (265 B, al 50, mk 24), `(word)index` and `word slot`
// local 139/139 (265 B), moving 0x21a100 after 0x21cc60 148, `do { if (audible != 1) break; ... } while (false)` 148,
// `for` + `data_find_index` + `continue` 148, and no-break inner `while` bitmap scan 168 (286 B) all keep 0x11bed0
// expanded; on HEAD 77, hoisted `spatial` ptr 80 (217 B, al 76). Diagnostic (reverted): file-scope `#pragma
// inline_depth(0)` around 0x21a100 with `__forceinline` walk helpers 178 (115 B, 4 calls: pragma overrides
// `__forceinline` too). Still BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane GC r52 (11 compiled untried fast trials with all 11 peers 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH each run and 0 caveats on 0x21a100; control 77 at
// 217/217 B, +0x1, al=79, mk=52; body unchanged): on HEAD 77, hoisted `data->data` elements base ptr 85 (224 B), signed
// `index >= 0` entry/latch 85 (208 B), inline member method on `s_type_5ef569` 77 (identical), and `data_find_index` +
// if/else latch 77 (identical) all keep 0x11bed0 expanded; on round 88's datum walk (148, 271 B), inline member method
// on `s_type_5ef569` 148 (271 B), `if (data->high_water_index > 0)` 163 (281 B), `if (sound->salt != 0 && audible == 1)`
// 161 (281 B), `if (looping_sound_system_available())` 192 (303 B), and a template datum-walk iterator class 138 (158 B,
// 6 calls: iterator methods outline while 0x11bed0 still expands) all expand 0x11bed0; adding two extra conditional levels
// (`if (data->valid && data->high_water_index > 0)` 98 at 233 B, al=12, mk=10, and guarded do-while + `sound->salt != 0
// && audible == 1` 65 at 217/217 B, +0x12, al=14, mk=7; NOT kept: hand-inverted loop and extra salt check not in retail)
// pushes 0x11bed0 out of line with verbatim retail tail. Still BLOCKED-BY 0x11bed0's inline decision. Body unchanged.
// M3 lane GC r55 (12 compiled untried fast trials with all 11 peers 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH each run and 0 caveats on 0x21a100; control 77 at
// 217/217 B, +0x1, al=79, mk=52; body unchanged): on round 88's datum walk (148, 271 B, 0x11bed0 expanded), direct
// `LOOPING_SOUNDS` macro with `sound` local kept 148 (271 B, identical), pool-stride `data->size * (index & 0xffff)` 142
// (265 B), 1-case `switch (sound->source.audible)` 161 (281 B), 2-case `switch` with `continue` in a `for` loop 163
// (282 B), a file-local inline spatial-position reference helper 136 (265 B, al=50, mk=24), `(byte)sound->source.audible
// == 1` 148 (271 B), hoisted `high_water` and `bitmap` locals 175 (290 B), inline datum-index `if`/`else` statements
// without `data_datum_index` 113 (249 B), and raw inner bitmap `for` scan in the latch 148 (271 B) all keep 0x11bed0
// expanded (`c=2`); on HEAD 77, 1-case `switch` 81 (222 B), `if (audible != 1) {} else` 77 (217 B, identical), and `for`
// indexing `((s_type_5ef569 *)data->data)[index]` directly 86 (207 B) all keep 0x11bed0 expanded. Still BLOCKED-BY
// 0x11bed0's inline decision. Body unchanged.
// M3 lane 1 r228 (fast with 0x11bed0, 0x11be90, 0x21dde0, 0x125920, 0x1d48f0, 0x14a280, 0x16bc00, 0x219d90, 0x219cc0
// and 0x21cf80 listed; control 77): the cause measured rather than reshaped. A one-file link of the walk with a
// stand-in entry, searching the inline threshold for the smallest value that still expands 0x11bed0, reads that
// callee's cost per site. With 0x14a280's file linked beside it: round 88's walk site 46, 0x21dde0's unconditional
// loop site 43, 0x16f120's `for` + `if` site (its pragma removed) 50; one written level more on the walk 48 to 52,
// two 60 to 64, and the image's effective limit sits near 56.7 (the build's 81 scaled), so retail's pattern
// (expanded at 0x21dde0 only) needs this callee 11 to 13 units dearer, or the limit that much lower: one extra
// top-level store in 0x11bed0 adds 7, two add 14. The reading depends on what the link knows about the nested
// callee: 0x14a280 left undefined, or compiled outside link-time code generation, reads 59 / 55 / 65 (retail's
// pattern exactly) because the bsp index is then reloaded after the call; with the index in a local the reading is
// 46 again and the code is retail's, so cost and code cannot both be retail's that way. 0x14a280 also writing an
// unrelated global 46, writing the bsp index 51; object order no change; 0x11bed0's file at /Ox, /G7 or /Oy- 46,
// at /O1 or /Os 34. Forms of 0x11bed0 that compile to the same code read the same cost (an unused local, inline
// accessors, a cluster local, a trailing return, the leaf read back, a function-scope leaf local, the NONE stores
// swapped, a bsp pointer local, a bool local). Image trials, all reverted: round 88's walk 148 (271 B); 0x11bed0
// with both arms through 0x11be90 MATCH itself but this 160 (281 B) and 0x21dde0 1; those arms swapped 0x11bed0
// 22, this 159, 0x21dde0 18; 0x11bed0 as two conditional expressions testing the global twice 27; a NONE default
// with the call and the cluster under `!= NONE` tests 33 (78 B); the leaf by an if/else and the cluster by a
// second `== NONE` if/else 32 (91 B); the same two statements storing straight into `location` and reading the
// leaf back 0x11bed0 and 0x21dde0 MATCH (the repeated test of the global merges) and this 148, still expanded;
// the walk with one implied level 148, and 160 on the 0x11be90 form. Body unchanged. Still BLOCKED-BY 0x11bed0's
// inline decision: a calibration of 11 to 13 cost units on this callee, with no source form found that supplies it.
// M3 lane 5 r311 (H2M_FAST with the eleven peers listed above, all MATCH each run; control 77, aligned 79, register-masked
// 62). Loop shapes on this absolute-index walk: the advance through the called 0x16bc00 scan 130 (165 B); the first
// pointer as one conditional expression like the advance 77 (same code); the advance as an assignment and an if like
// the first 77 (same code); a plain `while (index != NONE)` loop forming the element pointer in its body 100 (191 B,
// aligned 74, masked 43); that with the called scan for the advance 148 (147 B). 0x11bed0 stays expanded in all five.
// Body unchanged; still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 11 r227 (H2M_FAST with 0x11bed0, 0x11be90, 0x21dde0, 0x125920, 0x14a280, 0x16bc00, 0x219d90, 0x219cc0 and
// 0x21cf80, all MATCH each run; three forms confirmed by the plain fast check). On 0x21cf80's datum walk (first index
// through the called scan, later ones inline): the call written directly 148 (271 B, 0x11bed0 expanded); a file-local
// helper holding the audible test and the call 88 (197 B: the helper stays out of line, the file is /Ob1); that
// helper marked `inline` 148 (expanded, with 0x11bed0 expanded inside it); the test in the loop and a helper holding
// only the call 78 (203 B); main's absolute-index walk with the first helper 171. Retail expands 0x11bed0 in 0x21dde0
// (loop, no test) and calls it here and in 0x125920, so the site sits on the inliner's limit. Body unchanged; still
// BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 6 r310 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280 and 0x1d48f0, all MATCH; control 77):
// the latch's conditional written NONE-first 77 (same code); both sound pointers as array-element addresses 77 (same
// code); the first index tested `>= 0` 78; the pool local const 77 (same code); the first sound through the existing
// datum_get_absolute_inlined 106 (240 B). 0x11bed0 stays expanded in all five; still BLOCKED-BY its inline decision.
// Body unchanged.
// M3 lane 5 r317 (H2M_FAST with 0x11bed0, 0x21dde0, 0x125920, 0x14a280 and 0x1d48f0, all MATCH; control 77). Whether
// a pointer variable at the call cools the site as it does elsewhere: round 88's walk re-measured 148 (271 B); with
// the call's two addresses taken through a spatial-block pointer in the arm 136 (265 B); with a source pointer for
// the test and the call 160 (281 B); main's walk with the spatial-block pointer in the arm 72 at 217 B (a one-use
// pointer, lead only); with the source pointer 77 (same code). 0x11bed0 stays expanded in all five. Body unchanged;
// still BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 15 r218 (H2M_FAST with 0x11bed0, 0x11be90, 0x21dde0, 0x125920, 0x14a280, 0x16bc00, 0x219d90, 0x219cc0,
// 0x21cf80 and 0x1d48f0, all MATCH each run; control 77 at 217/217 B, +0x1). On round 88's datum walk: the sound
// pointer declared at function scope 148 (271 B); the call through a block-local reference to the sound's source 148
// (271 B); the absolute index named once and used for the element and the next scan's start 116 (249 B). On this
// body: the reference to the source in the audible arm 77 (same code); the first sound's NULL initialiser ahead of the
// first scan 77 (same code). 0x11bed0 stays expanded in all five. Body unchanged; still BLOCKED-BY 0x11bed0's inline
// decision.
// M3 lane 16 r264 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0, 0x219cc0,
// 0x21cf80 and 0x11be90, all MATCH each run; control 77 at 217 B; round 88's datum walk re-measured 148 at 271 B).
// Forms: the sound pointer added ahead of the audible test 77 (same code: the loop's own test folds it); the location
// filled through a block-local copy stored back after the call, as matched 0x125920 spells its site, 96 (234 B); on
// round 88's walk, the sound pointer ahead of the audible test 161 (281 B: the test is emitted), the local copy 170
// (287 B), and `index != NONE` after the audible test 161 (281 B, emitted). 0x11bed0 stays expanded in all five.
// Body unchanged; still BLOCKED-BY 0x11bed0's inline decision (calibration).
// M3 lane 3 r383 (H2M_FAST with 0x11bed0, 0x16bc00, 0x219d90, 0x125920, 0x14a280 and 0x1e1500, MATCH each run; control 77
// at 217 B): the first sound as a conditional expression, the first sound set by if/else, the latch's sound set by
// if/else, both by if/else, and a `for` with the sound update in its header 77 each (same code). Body unchanged; still
// BLOCKED-BY 0x11bed0's inline decision.
// M3 lane GC r62 (12 untried compiled fast trials with all 11 peers 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run; control 77 at 217/217 B, +0x1, al=79,
// mk=52; body unchanged): on round 88's datum walk (7), a `for` loop with the inline datum-index scan in its increment
// (no `continue`), separate `s_location &` and `point3f const &` references inside the `if`, a plain POD two-field
// walk struct stepped by a file-local inline helper, `index != NONE` latch polarity with `data_find_index`, and
// `s_record_pool *const &data = LOOPING_SOUNDS` all score 148 (271 B, 0x11bed0 expanded); existing `datum_get_inlined`
// 182 (297 B) and with `if (sound && sound->source.audible == 1)` 166 (283 B, 0x11bed0 still expanded despite the
// extra high-water/salt/null checks). On HEAD 77 (5): `for (long index = function_16bc00(data, 0); index != NONE; ...)`
// 100 (191 B), separate `s_location &`/`point3f const &` references 77 (same code), `s_record_pool *const &data` 77
// (same code), `datum_get_inlined(data, data_datum_index(data, index))` 234 (331 B), and an `audible != 1` split-latch
// `continue` 198 (312 B). 0x11bed0 stayed expanded in all twelve. Body unchanged; still BLOCKED-BY 0x11bed0's inline
// decision.
// M3 lane GC r65 (12 untried compiled fast trials with all 11 peers 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run and 0 caveats on 0x21a100; control 77
// at 217/217 B, +0x1, al=79, mk=52; body unchanged): on round 88's datum walk (148, 271 B, 0x11bed0 expanded), a
// file-local unchecked inline element getter, a file-local inline per-index update helper, a file-local inline
// datum-latch helper, byte-stride pointer arithmetic, a file-local inline audible predicate, and direct
// `data_datum_index(data, function_16bc00(data, 0))` entry all score 148 (271 B, al=53, mk=34); outer `if (data !=
// NULL)` 151 (271 B), and with a file-local inline spatial-update helper 144 (268 B, mk=28); shared `word` slot for
// element lookup and latch start 139 (265 B); explicit `short *` salt lookup in the latch 132 (259 B). On HEAD 77:
// byte-stride pointer arithmetic 77 (identical) and a file-local inline spatial-update helper 72 (217/217 B, al=92,
// mk=62, -5 under bar and one-caller helper, not kept). 0x11bed0 stayed expanded in all twelve. Body unchanged; still
// BLOCKED-BY 0x11bed0's inline decision.
// M3 lane 11 r240 (H2M_FAST with 0x11bed0, 0x16bc00, 0x125920 and 0x21dde0, all MATCH each run; control 77). Single
// levels measured one at a time before, combined: on round 88's datum walk the type test held in a named bool 148
// (271 B); that walk as a `for` with the named bool and `continue` ahead of the call 148; with an early return on an
// empty pool as well as the named bool 148 (same code each); main's walk with the named bool 77 (same code); a `for`
// through next_sound_datum at both sites with the named bool 86 (231 B). 0x11bed0 stays expanded in all of them: the
// combined levels fold before the link's decision as the single ones do. Body unchanged; still BLOCKED-BY 0x11bed0's
// inline decision.
// M3 lane GA r133 (18 untried compiled fast trials with all 11 peers 0x11bed0, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80,
// 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on 0x21a100; control 77 at
// 217/217 B, +0x1, al=73, mk=46; body unchanged): on round 88's datum walk (11), raw byte-mask test `(&source)[3] & 0xf
// == 1`, reading `LOOPING_SOUNDS` directly without `data`, guarded `if (index != NONE) do ... while`, and separate
// `s_location *`/`point3f const *` pointers all score 148 (`271 B`); `for` dropping the ternary in the latch 121
// (`249 B`); `if (index != NONE) start = ...` latch 145 (`269 B`); no `sound` local 150 (`281 B`); 3-case `switch`
// (`0/1/2/default`) and `audible >= 1 && audible <= 1` both 161 (`281 B`); nested `if (audible != 0) if (audible == 1)`
// 162 (`282 B`); pre-advance `index` + `audible != 1` `continue` 167 (`286 B`). On HEAD 77 (7): direct `LOOPING_SOUNDS`,
// `if` + `do-while`, and raw byte-mask test tie 77 (identical code); 3-case `switch` and `>= 1 && <= 1` 81 (`222 B`);
// no `sound` local 86 (`207 B`); pre-advance + `continue` 92 (`232 B`). `0x11bed0` stayed expanded (`c=2`) in all
// eighteen. Still BLOCKED-BY `0x11bed0`'s inline decision. Body unchanged at 77.
// M3 lane GB r135 (14 untried compiled fast trials with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0,
// 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on
// 0x21a100; control 77 at 217/217 B, +0x1, al=79, mk=52; body unchanged): on round 88's datum walk (8), `audible != 1`
// `goto` skip, constant-first `1 == audible`, and `s_record_pool_iterator` holding `data`/`datum_index` all score 148
// (`271 B, al=54, mk=34`); `s_sound_position &` reference inside `if` and a file-local inline helper taking
// `s_sound_position &` both 136 (`265 B, al=50, mk=24`); existing `record_pool_lookup` 113 (`252 B, calls=3`); existing
// `datum_get_absolute` 162 (`286 B, calls=3`); carrying `slot = index & 0xffff` across entry/latch 151 (`273 B`). On
// HEAD 77 (6): `audible != 1` `goto` skip ties 77 (same code); `s_sound_position &` reference inside `if` 72 (`217 B,
// al=92, mk=62`, -5 under bar and field reference, not kept); early `if (index == NONE) return;` + `do-while` 83
// (`206 B`); next start index local ahead of `if` 84 (`222 B`); existing `datum_get_absolute` 87 (`206 B,
// calls=4`); single sound-pointer assignment in `while` header 109 (`186 B`). `0x11bed0` stayed expanded in all
// fourteen. Still BLOCKED-BY `0x11bed0`'s inline decision. Body unchanged at 77.
// M3 lane GC r74 (12 untried compiled fast trials + 1 repro with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00,
// 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0
// caveats on 0x21a100; control 77 at 217/217 B, +0x1; round 88 datum walk rebuilt 148 at 271 B; body unchanged): on
// round 88's datum walk (7), a `for` loop with `s_type_5ef569 &`, an inline bitmap scan using existing
// `bit_vector_test`, an inline audible-predicate method on `s_type_5ef569`, a file-local inline `(data, index)` update
// helper, and `index != NONE`-first `start` ternary all score 148 (`271 B`); `(word)index` at both element lookup and
// latch 139 (`265 B`); typed `((s_type_5ef569 *)data->data)[next].salt` in the latch 134 (`261 B`). On HEAD 77 (5):
// inline bitmap scan via existing `bit_vector_test`, inline audible-predicate method on `s_type_5ef569`,
// `s_type_99c531 &` before `if`, pre-cleared `sound = 0` at the latch, and separate `s_location *`/`point3f const *`
// pointers inside `if` all tie 77 (`217 B`). `0x11bed0` stayed expanded (`calls=2`) in all twelve. Still BLOCKED-BY
// `0x11bed0`'s inline decision. Body unchanged at 77.
// M3 lane GC r76 (12 untried compiled fast trials with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0,
// 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on
// 0x21a100; control 77 at 217/217 B, +0x1, al=84, mk=52; body unchanged): on round 88's datum walk (7), a file-local
// inline helper taking `s_type_5ef569 &`, byte-shift audible test `((byte *)&sound->source)[3] << 4 == 0x10`, and
// explicit `goto` back-edge loop all score 148 (`271 B, al=68, mk=34`); signed `short` slot cast to `word` 139 (`265
// B`); existing `s_data_datum_iterator` with `data_datum_iterator_next` 138 (`158 B`, `0x11bed0` still expanded);
// existing `data_iterator_next_calling` at both steps 134 (`160 B`); `data_next_absolute_index_inlined` at entry too
// 206 (`313 B`). On HEAD 77 (5): explicit `goto` back-edge loop and the `s_type_5ef569 &` helper both tie 77 (`217 B`,
// identical code); `data_next_absolute_index_inlined` or `data_find_index` at entry 130 (`256 B`); existing
// `datum_get_absolute_inlined` at the latch 109 (`242 B`). `0x11bed0` stayed expanded in all twelve. Still BLOCKED-BY
// `0x11bed0`'s inline decision. Body unchanged at 77.
// M3 lane GD r80 (15 untried compiled fast trials with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0,
// 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on
// 0x21a100; control 77 at 217/217 B, +0x1, al=84, mk=52; body unchanged): on round 88's datum walk (10), typed
// `s_type_5ef569` salt packing at both entry and latch 116 (`251 B, mk=44`); existing `s_record_pool_iterator` with
// `data_iterator_next_calling` at entry and `data_iterator_next_inlined` at latch on `datum_index != NONE` 117 (`249
// B, mk=43`); a member spatial-pointer getter on `s_type_5ef569` 137 (`265 B, mk=28`); 32-bit dword and 16-bit word
// header masks, per-iteration `s_type_5ef569 *` base local inside the loop, `(short)audible == 1`, inline raw datum
// packing at entry, and named bitmap word/mask locals in the latch all 148 (`271 B, mk=34..36`); local `point3f` copy
// 190 (`301 B`). On HEAD 77 (5): 32-bit dword and 16-bit word header masks, per-iteration `s_type_5ef569 *` base in
// the latch, and `++index` inside `data_next_absolute_index_inlined` all tie 77 (`217 B`, identical code); local
// `point3f` copy 107 (`241 B`). `0x11bed0` stayed expanded (`calls=2`) in all fifteen. Still BLOCKED-BY `0x11bed0`'s
// inline decision. Body unchanged at 77.
// M3 lane GD r84 (12 untried compiled fast trials + 1 diagnostic with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00,
// 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats
// on 0x21a100; control 77 at 217/217 B, +0x1; body unchanged): on round 88's datum walk (8), open-coded entry and latch
// scan/salt-pack 139 (`263 B`), open-coded latch only 144 (`265 B`), file-local early-return inline bitmap scan 143
// (`268 B`), split absolute-index local at entry+latch or entry-only both 148 (`271 B`), 2-case `switch` without
// `default` and `(audible & 0xf) == 1` both 161 (`281 B`), hoisted `byte *` pool base with `data->size` stride 165
// (`282 B`). On HEAD 77 (4): `(audible & 0xf) == 1` 80 (`222 B`), file-local early-return inline bitmap scan 83
// (`223 B`), mixed `index != NONE` guard + `while (sound != 0)` do-while 83 (`206 B`), early return + `while (true)`
// with `break` 96 (`193 B`). `0x11bed0` stayed expanded in all twelve. Diagnostic (reverted): file-scope `#pragma
// inline_depth(0)` with open-coded entry/latch walk 100 (`195 B`: keeps `0x11bed0` out of line, but folds away retail's
// inline-helper `index == NONE` and `start >= 0` checks). Still BLOCKED-BY `0x11bed0`'s inline decision. Body unchanged at 77.
// M3 lane 5 r325 (H2M_FAST with 0x11bed0, 0x21dde0 and 0x125920, all MATCH each run; round 88's walk in 0x21cf80's
// spelling 148 at 271 B). On that walk: the index as an unsigned `dword` 148; a `for` with the latch in its header and
// `if (audible != 1) continue;` 148; `register` on the index and the sound 148; the call as a conditional expression
// statement 148; the next start computed ahead of the audible test 141 (265 B). 0x11bed0 stays expanded in all five
// (0x21cc60, in this file, keeps its call out of line two conditionals deeper). Body unchanged; still BLOCKED-BY
// 0x11bed0's inline decision.
// M3 lane GD r89 (14 untried compiled fast trials + 1 repro with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00,
// 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0
// caveats on 0x21a100; control 77 at 217/217 B, +0x1; round 88 datum walk rebuilt 148 at 271 B; body unchanged):
// existing `data_datum_iterator_next_inlined` (reading `iterator.datum` directly or through a `sound` local) and
// `data_iterator_next_inlined` all score 96 (`199 B`, `calls=1`); `data_datum_iterator_next_called` 134 (`160 B`,
// `calls=2`); existing `record_pool_next_used` at entry and latch 144 (`150 B`, `calls=3`) and at entry only with
// inline datum latch 106 (`239 B`, `calls=2`); existing `record_pool_iterator_step` 149 (`147 B`, `calls=3`); plain
// `for` loop with `next_sound_datum` at entry and latch 86 (`231 B`, `calls=3`). On round 88's datum walk (4): an
// inline location-update member method on a derived `s_sound_position` view 136 (`265 B, mk=24`); `s_location *` and
// `point3f const *` hoisted ahead of `if` and `while (true)` with `break` both 148 (`271 B`); explicit non-NONE
// ternary ahead of `data_datum_index` 144 (`265 B`). On HEAD 77 (2): `s_location *`/`point3f const *` hoisted ahead
// of `if` ties 77 (`217 B`); the derived `s_sound_position` member method 72 (`217 B, al=85, mk=55`, -5 under bar and
// one-caller helper, not kept). `0x11bed0` stayed expanded in all fourteen. Still BLOCKED-BY `0x11bed0`'s inline
// decision. Body unchanged at 77.
// M3 lane GC r88 (14 untried compiled fast trials + control + repro with all 12 matched peers 0x11bed0, 0x11be90,
// 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every
// run, 0 caveats on 0x21a100; control 77 at 217/217 B, +0x1, al=84, mk=52; round 88 datum walk repro 148 at 271 B; body
// unchanged): on round 88's datum walk (10), a file-local enum constant, a file-local in-out pointer step helper,
// `s_type_5ef569 &` with `while` and `data_find_index`, a local 4-bit bitfield view struct, and a `for` loop with
// `data_datum_index(data, function_16bc00(data, 0))` and `data_find_index` all score 148 (`271 B`); a C++ operator
// iterator class (`operator bool`/`operator++`/`operator->`) and dropping `sound` with `data_find_index` both 150
// (`281 B, mk=28`); `(index & 0xffff) < data->high_water_index` in `while` 164 (`282 B`); hoisting only `high_water`
// ahead of an inline bitmap latch 166 (`282 B`); a file-local template inline updater 88 (`197 B, mk=9`, template
// helper outlines under `/Ob1`). On HEAD 77 (4): a file-local inline element-or-null getter and the byte-shift audible
// test both tie 77 (`217 B`); `index < data->high_water_index` in `while` 79 (`222 B`); a file-local template inline
// updater 171 (`122 B`, helper outlines under `/Ob1`). `0x11bed0` stayed expanded at every direct call site. Still
// BLOCKED-BY `0x11bed0`'s inline decision. Body unchanged at 77.
// data_datum_iterator_set_current at the first slot or the next 148/147, both with separate slot and handle 119.
// One slot loop using its packed index for both lookup and advance 77, the record and absolute index 100, the
// record and packed index 87. Testing the packed index after the slot gave 79 with the typed lookup or 86 with
// the current record. Carrying that record and handle between searches 92, starting via the bool iterator 107.
// Bool entry then the packed walk 146, bool steps indexing by handle or slot 124/92, called steps by handle 105.
// All expand 0x11bed0. The 77 form packs once per pass and still saves EBP after the first scan.
// Ending the packed walk on the resolved record gave 163/134 with the inline/called salt check,
// 178/155 with the low slot. Signed and unsigned byte slots both gave 80 on the record walk and
// 91 on the index walk. A byte slot for lookup and advance from a packed handle gave 116.
// Updating and advancing in one step gave 148/100 for handle/slot, 211/93 for iterator success
// or record, 82 with the success step expanded, 213/81 returning packed success or the next slot.
// The two short bodies call the whole step. All other forms still expand 0x11bed0.
// Boolean selection of both spatial fields by sound or handle 135/135, the block 136, the record 148.
// Boolean step by handle or slot 148/145, separate begin and advance 148, returning the sound or
// spatial block 168/160. Three typed visitors 286 each, walking from a supplied handle 243.
// Native advance primed with a handle or slot 128/109, choosing the scan by iterator slot 144.
// A first slot guard, data_datum_iterator_set_current and boolean advance give 135 by record,
// 133 by handle. A packed advance or a common slot pack then gives 79 at 217 bytes with the
// call at +0x66, but the empty slot exits before the handle test and EDI holds the handle.
// A direct boolean advance with that guard or data_datum_index, a validity result alone or
// with a spatial result, and a boolean step primed by handle, slot, empty handle or filtered
// record all give 148. The query expands again in all eight.
// The packed for loop with the full advance in its increment still expands the location query. Selecting a nullable
// record, source or position, by a branch or a continue, gave 167/163/137 each way. A separate success return gave
// 148/148/136, a single result and conditional output 167/167/148. Packing at the loop test gave 85 from the handle,
// 85 without the restart, 94 advancing the slot and 85 with data_find_index. Typed and checked pointer tests 136/163.
// Two range exits restored the call at 54 in either order, positive intervals and byte bounds 65 each way. Low nibble
// bounds, excluding the outside ranges, separate low and upper bits or a low-bit test in range 57 each, two bit pairs
// 89/71. NOT kept: split comparisons and changed branches. The 54 is held as a patch. It calls at +0x6c instead of +0x66.
// It sign-extends the mode and jumps twice where retail masks and jumps once.
// M3 lane GB r163 (45 untried compiled fast trials across 3 batches with all 12 matched peers 0x11bed0, 0x11be90,
// 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every
// run, 0 caveats on 0x21a100; control 77 at 217/217 B, +0x1; body unchanged): putting the inline datum-advance
// expression in a `for` loop's increment raises the call site's inline cost above a `while` loop's so one outer `if`
// now keeps 0x11bed0 out of line. Under `if (slot != NONE)`, plain `for` with the inline ternary increment scores 79
// (`217/217 B`, verbatim retail loop body, `0x11bed0` call and tail; differs only in delayed `push ebx` and empty-slot
// epilogue jump) using `data_datum_index`, inline salt packing, `data_find_index`, or `long index = NONE` declared
// ahead of `if` or `data`; dropping the latch ternary scores 97 (`197 B`, still out of line); moving the advance out
// of the `for` increment into the loop body (with or without `start`) or using `while` (with inline packing,
// `data_datum_index`, `data_datum_iterator_set_current`, `data_find_index`, or `index = NONE` before `if`) reverts to
// 148 (`271 B`, expanded; without the latch ternary 118 at `250 B`). Adding `if (data->high_water_index > 0)` above
// `if (slot != NONE)` with `while` also gives 79 (`217 B`, out of line). On round 88's walk without a redundant outer
// `if`, `for` with the inline ternary increment (via `next_sound_datum` or `data_datum_index(data, function_16bc00)`),
// `while` with inline ternary, `if (slot != NONE)` setting `index` before `for`, `slot != NONE ? data_datum_index :
// NONE`, `audible != 1` `continue`, `data_find_index`, `bool audible`, direct `LOOPING_SOUNDS`, `s_type_5ef569 &`,
// `dword index`, outer `sound`, and separate location/position pointers all still expand at 148 (`271 B`); spatial
// pointer before or inside `if` 136 (`265 B`), `(word)index` 142 (`265 B`), no `sound` local 150 (`281 B`), source
// pointer (either scan) 160 (`281 B`), `(audible & 0xf) == 1` 161 (`281 B`), `if (data->actual_count > 0)` 163
// (`281 B`), unsigned latch range 139 (`265 B`), and an outer bitmap-word loop 101 (`195 B`). On HEAD 77: `while
// (sound != 0)` inside `if (index != NONE)` ties 77 (`217 B`), `if (data->actual_count > 0)` 82 (`222 B`), unsigned
// latch range 86 (`207 B`). Diagnostic (held as a patch, NOT kept: `if (index != NONE)` repeats the `for` test):
// `long index = next_sound_datum(data, NONE); if (index != NONE) for (; index != NONE; inc)` hits a byte match at
// `217 B` with all 13/13 peers MATCH, whereas the same guard around `while` stays 148 (`271 B`). Still BLOCKED-BY
// `0x11bed0`'s inline decision without a redundant outer test. Body unchanged at 77.
// M3 lane 15 r232 (fast screens with 0x11bed0, 0x16bc00, 0x219d90, 0x125920 and 0x219cc0, all MATCH; control 77 at
// 217 B): the spatial block named once (`s_sound_position *spatial`) for the location and position arguments 72 (217 B,
// a five-point positional change only: 0x11bed0 still expanded, the walk's registers rotate); the latch through the
// out-of-line scan 0x16bc00 as well as the head 130 (165 B); the walk as a `for` over the absolute index with the
// element formed in the body 100 (191 B), the same with both steps through the inline scan 106 (239 B); the pool read
// from the global at each use 77 (same code). Still BLOCKED-BY 0x11bed0's inline decision (calibration).
// andrewnakas lanes HP and HS (reduced image, control 77; LTCG inline-decision trace). The one semantic difference
// is 0x11bed0 expanded here where retail calls it: size 86, cost 81, site frequency 4.5, final 60 (< 71). The cost
// follows 0x11bed0's generated code, not its spelling: same-code forms (the leaf half through 0x11be90, 0x11be90 in
// both arms) keep 86 and 0x11bed0 MATCH; code-changing forms move it (if/else cluster store 75, early-return 90,
// ternary argument 75 with 0x11bed0 35). With retail's cost equal to ours, retail's call needs a site frequency of
// 1.59 or less (0x1d48f0's site is 2.46 and retail calls there too); every loop shape here is 2.5 or more at the
// audible test, and only two more 50/50 tests reach it (the redundant `&& data && sound` form). 0x11bed0 is not
// never-inlined in retail: 46 calls in 41 functions, plus expanded copies in 0x21dde0 (at 0x21de3b), 0x16cee0,
// 0x16f280 and 0x17c0e0, so `#pragma auto_inline(off)` on it costs 0x11bed0 19, 0x125920 11, 0x14a280 14, 0x1697c0
// 111, 0x17c0e0 137, 0x1e1500 42 and 0x21dde0 137 (an /Ob0 or /Ob1 file region works through the same eligibility).
// The lever has to be this site's frequency. Body unchanged.
// M3 lane GA r165 (28 untried compiled fast trials across 2 batches on the `for`-increment datum walk with all 12
// matched peers 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0,
// 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on 0x21a100; control 77 at 217/217 B, +0x1, al=79, mk=62; body
// unchanged): on `for (long index = next_sound_datum(data, NONE); index != NONE; inc)`, every single added enclosing
// branch pushes 0x11bed0 out of line: early `if (index == NONE) return;` before `for (; index != NONE; inc)` hits a
// byte match at `217 B` with 13/13 peers MATCH (NOT kept: repeats the `for` test, held as a patch); `if (data)` 24
// (`217/217 B, al=9, mk=7`, verbatim retail loop body and tail, emits entry `test ebp, ebp` not in retail); `if
// (data->valid)`, `if (data->high_water_index > 0)`, and `if (data->actual_count > 0)` 56 each (`217 B`); `audible !=
// 0 && audible == 1` 54 (`217 B`); `salt != 0 && audible == 1` 65 (`217 B`); a file-local nullable element getter with
// `if (sound && ...)` or nested `if (sound)` 79 each (`205 B, mk=16`); existing `datum_get_inlined` or
// `datum_get_absolute_inlined` with `if (sound && ...)` 87 / 96 (`223 / 233 B`). None of those is keepable (extra
// branches absent in retail or redundant loop test). Every non-redundant `for`-increment form without an extra branch
// still expands 0x11bed0: `?:` ternary call, a file-local inline datum-advance helper, pre-declared `index`, a C++
// iterator class, `s_record_pool_iterator` holding `datum_index`, file-local inline sound-update and predicate helpers,
// and an inline member method on a derived sound view all 148 (`271 B`); inline spatial-update helper 136 (`265 B`),
// inline source-update helper 160 (`281 B`), 1-case / 3-case `switch` and switch predicate helper 161 (`281 B`),
// nullable element getter without `if (sound)` 146 (`267 B`), `datum_get_inlined` without `if (sound)` 182 (`297 B`),
// local `s_location` copy 170 (`287 B`), and `for` with `data_iterator_next_calling`/`data_iterator_next_inlined` 93
// (`227 B`). Still BLOCKED-BY `0x11bed0`'s inline decision without an extra branch level. Body unchanged at 77.
// M3 lane 5 r335 (H2M_FAST with 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0, 0x219d90, 0x21cf80, 0x21a1e0, 0x125920,
// 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH each run; on this body): the advance (next index and next record)
// done ahead of the update, the update through the current record 92 (232 B); a typed records pointer read once from
// the pool for the first record and the latch 85 (224 B); the scans swapped (the inline scan first, the called 0x16bc00
// scan at the latch) 91 (204 B); the next index named ahead of the update and used for the latch's record 79 (217 B);
// the first two together 95 (231 B). 0x11bed0 stays expanded in all five. Body unchanged; still BLOCKED-BY 0x11bed0's
// inline decision.
// M3 lane GA r171 (10 untried compiled fast trials with all 12 matched peers 0x11bed0, 0x11be90, 0x16bc00, 0x219cc0,
// 0x219d90, 0x21cf80, 0x21a1e0, 0x125920, 0x14a280, 0x1d48f0, 0x21dde0 and 0x21cc60 MATCH every run, 0 caveats on
// 0x21a100; control 77 at 217/217 B, +0x1, al=60, mk=30; body unchanged): on the `for`-increment datum walk, 6-case,
// 8-case and full 16-case `switch (sound->source.audible)` all fold empty cases ahead of inlining and stay expanded at
// 161 each (`281 B`; 8-case `switch` on HEAD 81 at `222 B`); file-local `for` or `do`/`while` `bit_vector_test` scans
// and a `for` loop with `if (index == NONE) break;` all stay expanded at 148 (`271 B`); a file-local `while` bit-scan
// 143 (`268 B`) and `data->size` stride 142 (`265 B`) also expand 0x11bed0; `if (audible == 0) {} else if (audible ==
// 1)` keeps 0x11bed0 out of line at 54 (`217/217 B, +0x41, al=23, mk=5`, NOT kept: emits an extra `test cl, cl; je`
// absent in retail). Still BLOCKED-BY `0x11bed0`'s inline decision without an extra branch level. Body unchanged at 77.
// @retail 0x21a100
void looping_sound_update_locations(void)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = function_16bc00(data, 0);
	s_type_5ef569 *sound = 0;
	if (index != NONE)
		sound = (s_type_5ef569 *)data->data + index;
	while (sound != 0)
	{
		if (sound->source.audible == 1)
			function_11bed0(&sound->source.spatial.location, &sound->source.spatial.position);
		index = data_next_absolute_index_inlined(data, index + 1);
		sound = index != NONE ? (s_type_5ef569 *)data->data + index : 0;
	}
}

/* Runtime track storage starts at +0x88. Keep the tail as a byte view until
   all of the retail array bounds have been recovered. */
struct s_type_06b94f
{
	long sound_index;
	dword permutations;
	dword field_8_4;
	char field_c_4;
	char next_state;
	byte completed_count;
	byte unknown0f;
	real gain;
	inline byte notify_completion(void) { return ++completed_count; }
};

struct s_type_a82d9f
{
	byte unknown00[8];
	long sound_definition_index;
	real period_lower;
	real period_upper;
	byte unknown14[4];
	dword flags;
	real yaw_lower;
	real yaw_upper;
	real pitch_lower;
	real pitch_upper;
	real distance_lower;
	real distance_upper;
};

struct looping_sound_track_definition
{
	long unknown00;
	dword flags;
	dword value08;
	real fade_in_duration;
	real fade_out_duration;
	long start_group;
	long start_sound_index;
	long loop_group;
	long loop_sound_index;
	long end_group;
	long end_sound_index;
	long alternate_loop_group;
	long alternate_loop_sound_index;
	long alternate_end_group;
	long alternate_end_sound_index;
	short effect;
	short unknown3e;
	long alternate_start_group;
	long alternate_start_sound_index;
	long alternate_transition_group;
	long alternate_transition_sound_index;
	real crossfade_duration;
	real alternate_fade_out_duration;
};

struct looping_sound_definition
{
	dword flags;
	byte unknown04[8];
	real minimum_distance;
	real maximum_distance;
	byte unknown14[8];
	long track_count;
	looping_sound_track_definition *tracks;
	long detail_sound_count;
	s_type_a82d9f *detail_sounds;
};

/* A playing sound's list links are inside its loop state at +0x5c. */
struct s_looping_track_links
{
	long controller_index;
	char track_index;
	byte flags;
	char synch_state;
	char unknown07;
	dword field_8_4;
	dword permutations;
	long next_sound_index;
	long previous_sound_index;
};

struct s_looping_track_sound
{
	short salt;
	char state;
	byte unknown03;
	union
	{
		word flags;
		struct
		{
			word unknown04 : 3;
			word transition_pending : 1;
			word unknown04mid : 2;
			word stop_requested : 1;
			word looping : 1;
			word unknown04bit8 : 1;
			word channel_initialized : 1;
			word unknown04hi : 6;
		};
	};
	short sound_class;
	byte unknown08[4];
	long definition_index;
	long looping_sound_index;
	s_sound_source_callbacks const *callbacks;
	s_type_99c531 source;
	s_looping_track_links loop;
	byte unknown74[0x8c - 0x74];
	long time;
	real pitch;
	dword track_value;
	dword field_8_4;
	char pitch_range_index;
	char permutation_index;
	short current_chunk_index;
	byte priority;
	char listener_index;
	short chunk_index;
	char unknowna4;
	byte unknowna5[3];
	long handle;
	short channel_index;
	short fade_curve;
	long fade_gain_bits;
	long fade_start_time;
	long fade_end_time;
};

static inline s_type_06b94f *looping_track_get(long index, short track_index)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
	return (s_type_06b94f *)sound->track_storage + track_index;
}

static inline s_looping_track_sound *track_sound_get(s_record_pool *data, long index)
{
	return (s_looping_track_sound *)data->data + (index & 0xffff);
}

// @retail 0x21aeb0
long function_21aeb0(long definition_index, short sound_class, long identifier, long controller_definition_index)
{
	long result = NONE;
	if (looping_sound_system_available())
	{
		result = record_pool_allocate(LOOPING_SOUNDS);
		if (result == NONE)
			goto done;
		{
			s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (result & 0xffff);
			sound->sound_class = sound_class;
			sound->definition_index = definition_index;
			sound->identifier = identifier;
			sound->controller_index = function_219a90(controller_definition_index);
			sound->playing_sound_count = 0;
			sound->flags = 0;
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
			for (long i = 0; i < definition->detail_sound_count; i++)
			{
				s_type_a82d9f *detail = &definition->detail_sounds[i];
				real delay;
				if (detail->flags & 4)
					delay = 0;
				else
					delay = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
				sound->detail_sound_times[i] = (long)(delay * 1000.f + (real)((s_looping_sound_system *)g_4e6380)->time);
			}
			if (definition->flags & 0x30)
			{
				c_class_219e90 *controller = controller_get(sound->controller_index);
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage;
				for (long i = 0; i < definition->track_count; i++, track++)
				{
					if (controller->definition_index == NONE)
						random_next(&controller->field_8_4);
					track->field_8_4 = controller->field_8_4;
				}
			}
		}
	}
done:
	return result;
}

/* walks a track's ring of playing sounds once, from its first sound */
struct s_track_sound_iterator
{
	long first;
	long index;
	long count;
};

static inline void track_sound_iterator_new(s_track_sound_iterator *iterator, long first)
{
	iterator->first = first;
	iterator->index = first;
	iterator->count = 0;
}

static inline long track_sound_iterator_next(s_track_sound_iterator *iterator)
{
	if (iterator->count > 0 && iterator->index != NONE)
	{
		s_looping_track_links *links = &track_sound_get(g_4e637c, iterator->index)->loop;
		iterator->index = links->next_sound_index;
		if (links->next_sound_index == iterator->first)
			iterator->index = NONE;
	}
	iterator->count++;
	return iterator->index;
}

// @retail 0x21b870
long looping_sound_find_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index)
{
	s_track_sound_iterator iterator;
	long index;
	track_sound_iterator_new(&iterator, looping_track_get(looping_sound_index, track_index)->sound_index);
	while ((index = track_sound_iterator_next(&iterator)) != NONE)
	{
		s_looping_track_sound *sound = track_sound_get(g_4e637c, index);
		if (sound->definition_index == definition_index &&
			(pitch_range_index == NONE || sound->pitch_range_index == pitch_range_index))
			return index;
	}
	return NONE;
}

// @retail 0x21bc80
void looping_sound_link_sound(long looping_sound_index, short track_index, long sound_index)
{
	s_type_06b94f *track = looping_track_get(looping_sound_index, track_index);
	s_looping_track_links *sound = &track_sound_get(g_4e637c, sound_index)->loop;
	if (track->sound_index != NONE)
	{
		s_looping_track_links *first = &track_sound_get(g_4e637c, track->sound_index)->loop;
		sound->next_sound_index = first->next_sound_index;
		sound->previous_sound_index = track->sound_index;
		first->next_sound_index = sound_index;
		track_sound_get(g_4e637c, sound->next_sound_index)->loop.previous_sound_index = sound_index;
	}
}

// @retail 0x21cf80
long function_21cf80(long definition_index, long identifier)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)data->data + (index & 0xffff);
		if (sound->definition_index == definition_index && sound->identifier == identifier)
			break;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
	return index;
}

// @retail 0x21bf00
bool __stdcall function_21bf00(long looping_sound_index, long definition_index, s_sound_marker const *marker, s_type_99c531 *source)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound)
	{
		c_class_219e90 *controller = controller_get(sound->controller_index);
		if (sound->controller_index == NONE || controller->synch_playback)
		{
			*source = sound->source;
			result = true;
			if (sound->identifier == (sound->definition_index | 0x6000))
				source->audible = 0;
		}
	}
	return result;
}

long const g_44a150[7] = { 1, 1, 2, 5, 5, 1, 6 };
long const g_44a16c[7] = { 3, 3, 2, 4, 4, 3, 6 };
long const g_44a188[7] = { 20, 28, 36, 64, 44, 72, 52 };

// @retail 0x21a050
long looping_sound_track_has_next_sound(s_type_06b94f const *track, looping_sound_track_definition const *definition)
{
	if (track->field_c_4 != track->next_state)
	{
		long offset = g_44a188[track->next_state];
		if (*(long const *)((byte const *)definition + offset + 4) != NONE)
			return true;
	}
	return false;
}

static inline bool looping_sound_track_transition_is_immediate(s_type_06b94f const *track)
{
	if ((1 << track->field_c_4) & 0x29)
	{
		if (g_44a16c[track->field_c_4] == track->next_state ||
			g_44a150[track->field_c_4] == track->next_state)
			return true;
	}
	return false;
}

// @retail 0x21a080
bool looping_sound_track_transition_requires_stop(s_type_06b94f const *track)
{
	return !looping_sound_track_transition_is_immediate(track);
}

// @retail 0x21c140
bool __stdcall looping_sound_positions_equal(point3f const *a, point3f const *b)
{
	return fabs(a->x - b->x) < 0.0001f && fabs(a->y - b->y) < 0.0001f && fabs(a->z - b->z) < 0.0001f;
}

struct s_looping_source_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word unknown : 8;
};

struct s_looping_source_tail
{
	long unknown30;
	real value34;
	real value38;
	short value3c;
	short value3e;
	long value40;
};

struct s_looping_spatialization
{
	dword flags;
	byte unknown04[0x24];
	long listener_gains[4]; /* decibels, as real bits */
};

long function_2197f0(real gain);
inline long function_1251e0(void const *definition, long gain_bits, real scale);
dword vector3d_compress(vector3f const *vector);

// @retail 0x21ac30
void __stdcall looping_sound_track_notify(long looping_sound_index, long definition_index, long sound_index, long arg_dc61a6)
{
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	if (!TEST_FIELD_BIT(playing->looping) || playing->fade_start_time <= playing->fade_end_time)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
		if (sound)
		{
			s_looping_track_links const *tracking = (s_looping_track_links const *)arg_dc61a6;
			byte *completed = &((s_type_06b94f *)sound->track_storage)[tracking->track_index].completed_count;
			++*completed;
		}
	}
}

// @retail 0x21acc0
bool __stdcall looping_sound_track_spatialize(long looping_sound_index, long definition_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound && sound->identifier == (sound->definition_index | 0x6000))
	{
		void const *definition = g_4e3b44[definition_index & 0xffff].bytes;
		s_looping_spatialization *output = (s_looping_spatialization *)spatialization;
		for (short i = 0; i < 4; ++i)
		{
			long gain_bits = function_2197f0(sound->listener_gains[i]);
			long value_bits = function_1251e0(definition, gain_bits, sound->source.scale);
			output->listener_gains[i] = decibels_add(sound->source.unknown08, value_bits);
		}
		output->flags |= 0x10;
		result = true;
	}
	return result;
}

// @retail 0x21adb0
void __stdcall looping_sound_track_stopped(long looping_sound_index, long sound_index, long unused)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	s_looping_track_links *tracking = &track_sound_get(g_4e637c, sound_index)->loop;
	long track_index = tracking->track_index;
	long next = NONE;
	if (tracking->next_sound_index != sound_index)
	{
		s_looping_track_links *previous = &track_sound_get(g_4e637c, tracking->previous_sound_index)->loop;
		s_looping_track_links *following = &track_sound_get(g_4e637c, tracking->next_sound_index)->loop;
		previous->next_sound_index = tracking->next_sound_index;
		following->previous_sound_index = tracking->previous_sound_index;
		next = tracking->next_sound_index;
	}
	if (sound)
	{
		--sound->playing_sound_count;
		s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
		if (track->sound_index == sound_index)
			track->sound_index = next;
	}
	if (tracking->controller_index != NONE)
	{
		c_class_219e90 *controller = looping_sound_controller_try_and_get(tracking->controller_index);
		if (controller && tracking->synch_state == NONE && controller->definition_index != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
	}
}

// @retail 0x21bfb0
bool __stdcall function_21bfb0(long looping_sound_index, long definition_index, s_sound_marker const *arg_dc61a6, s_type_99c531 *source)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	bool result = false;
	if (sound)
	{
		if (sound->source.audible)
		{
			source->spatial.velocity = sound->source.spatial.velocity;
			source->spatial.compressed_forward = sound->source.spatial.compressed_forward;
			source->spatial.location = sound->source.spatial.location;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag2))
				((s_looping_source_flags *)source)->flag2 = true;
			else
				((s_looping_source_flags *)source)->flag2 = false;
			s_looping_source_tail const *input = (s_looping_source_tail const *)sound->source.unknown30;
			s_looping_source_tail *output = (s_looping_source_tail *)source->unknown30;
			output->value34 = input->value34;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag3))
				((s_looping_source_flags *)source)->flag3 = true;
			else
				((s_looping_source_flags *)source)->flag3 = false;
			output->value38 = input->value38;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag4))
				((s_looping_source_flags *)source)->flag4 = true;
			else
				((s_looping_source_flags *)source)->flag4 = false;
			output->value3c = input->value3c;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag5))
				((s_looping_source_flags *)source)->flag5 = true;
			else
				((s_looping_source_flags *)source)->flag5 = false;
			output->value3e = input->value3e;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag6))
				((s_looping_source_flags *)source)->flag6 = true;
			else
				((s_looping_source_flags *)source)->flag6 = false;
			output->value40 = input->value40;
		}
		else
		{
			source->spatial.compressed_forward = vector3d_compress(g_4687a8);
			source->spatial.velocity = *g_4687a4;
		}
		source->spatial.position = *(point3f const *)arg_dc61a6;
		if (source->audible == 1)
		{
			source->spatial.position.x += sound->source.spatial.position.x;
			source->spatial.position.y += sound->source.spatial.position.y;
			source->spatial.position.z += sound->source.spatial.position.z;
		}
		result = true;
	}
	return result;
}

/* Retail folds this always-true callback with other identical functions
   at 0xa5750, already marked in unknown_09a9f0.cpp. */
static bool __stdcall looping_sound_tracking_data_equal(void const *, void const *)
{
	return true;
}

extern s_sound_source_callbacks const g_44a110 = {
	function_21bf00, looping_sound_track_notify, NULL,
	(bool (__stdcall *)(long, long, s_sound_source_view const *, s_sound_spatialization_view *))looping_sound_track_spatialize,
	looping_sound_track_stopped, NULL, looping_sound_tracking_data_equal, NULL
};

extern s_sound_source_callbacks const g_44a130 = {
	function_21bfb0, NULL, NULL, NULL, NULL, NULL,
	(bool (__stdcall *)(void const *, void const *))looping_sound_positions_equal, NULL
};

struct s_animation_ref;

struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void function_2192b0(s_animation_ref *ref, byte value);
	void function_219310(s_animation_ref *ref, short value);
};
struct s_packed_value;
struct s_set_ref;
struct s_sound;

struct s_looping_playback_definition
{
	word flags;
	byte unknown02[4];
	short sound_class;
	short pitch_range_base;
	char pitch_range_count;
	char playback_index;
};

struct s_short_bounds
{
	short lower;
	short upper;
};

struct s_looping_pitch_modifier
{
	byte unknown00[8];
	s_short_bounds pitch_bounds;
	byte unknown0c[8];
};

struct s_looping_sound_class
{
	byte unknown00[0xc];
	real gain_change_rate;
	byte unknown10[8];
	short pitch;
	byte unknown1a[0x38 - 0x1a];
};

struct s_looping_sound_tables
{
	byte unknown00[4];
	s_looping_sound_class *classes;
	byte unknown08[4];
	s_looping_pitch_modifier *pitch_modifiers;
};

dword function_2194c0(s_animation_ref *ref, s_packed_value *value);
void function_219560(s_packed_value *value, s_animation_ref *ref, dword data);
short function_219370(s_animation_state *state, s_animation_ref *ref);

// score 0 (was 16): fallback argument scheduling and final alignment byte differ;
// common result 10; sound/playback reorder 16, with common result 10; fallback guard 16;
// reordered direct fields 16, reused track 22, common direct fields 10; named range sum 10; set pointer 10;
// long set-index local 10; fallback arm first with common result 10; inline set accessor 10;
// function_2194c0 parameters as (ref, value) at its definition and every call 0 (callee not ours, held).
// Lane 17 round 2: parameters as (playback, sound, definition, ...), the order retail's callers set up
// (edx sound, then ecx playback, at 0x21b940 and 0x21c400): 10 here, 0x21b940 16 -> 14 (kept).
// Lane 13 round 66: the shared-state test as two bit tests 10 here (same code), 0x21c190 50 -> 35 (kept); a named
// set pointer in the fallback arm 10; 0x2194c0's parameters as (ref, value) everywhere (diagnostic, held) 0 again.
// Round 98 (m3 lane 16, plain; APPLIED 11-10 by the m3 coordinator, full check 0 lost, owners still matched), build/r98/held-21c190.patch: 0x2194c0 as (ref, value)
// at its definition and both calls is a byte match here (10 -> 0) with 0x2194c0 itself still matched.
// @retail 0x21cb90
dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_type_5ef569 *sound, looping_sound_definition *definition, long track_index, short arg_58ecd0, bool clear)
{
	dword result;
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
	{
		dword *permutations = &((s_type_06b94f *)sound->track_storage)[track_index].permutations;
		result = *permutations;
		if (clear)
			*permutations = 0;
	}
	else
		result = function_2194c0((s_animation_ref *)playback, (s_packed_value *)&g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0]);
	return result;
}

// @retail 0x21cbe0
void looping_sound_set_permutations(s_type_5ef569 *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short arg_58ecd0, dword permutations, short permutation)
{
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
		((s_type_06b94f *)sound->track_storage)[track_index].permutations = permutations;
	else
	{
		s_permutation_set *set = &g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0];
		function_219560((s_packed_value *)set, (s_animation_ref *)playback, permutations);
		((s_animation_state *)set)->function_2192b0((s_animation_ref *)playback, (byte)permutation);
	}
}

// @retail 0x21cc30
long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long arg_58ecd0)
{
	if (!(definition->flags & 0x30))
		return (short)function_219370((s_animation_state *)&g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0], (s_animation_ref *)playback);
	return NONE;
}

long function_126bd0(long definition_index);
real sound_get_maximum_distance(s_sound const *sound, long definition_index);
long __stdcall function_127d00(s_type_99c531 const *source, real maximum_distance, real *distance);
short function_218f50(s_looping_playback_definition *definition, short previous, real pitch);
short function_219110(s_set_ref *ref, short offset, dword *used_mask, short previous, dword *seed, bool *all_used, bool mirror);
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index, short chunk_index);
long __stdcall function_125e60(s_looping_track_sound *sound);

// Creates one looping track sound; byte-matched at 832 bytes.
// @retail 0x21b940
long function_21b940(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[track_index];
	long result = NONE;
	s_type_99c531 *source = &sound->source;
	if ((byte)function_126bd0(definition_index))
	{
		s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
		real maximum_distance = sound_get_maximum_distance((s_sound const *)source, definition_index);
		long listener_index = function_127d00(source, maximum_distance, NULL);
		if (listener_index != NONE)
		{
			result = record_pool_allocate(g_4e637c);
			if (result != NONE)
			{
				s_looping_sound_tables *tables = (s_looping_sound_tables *)g_51ebd4;
				s_looping_sound_class *sound_class = &tables->classes[playback->sound_class];
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
				s_looping_track_sound *playing = track_sound_get(g_4e637c, result);
				playing->listener_index = (char)listener_index;
				playing->channel_index = NONE;
				playing->flags = 0;
				playing->pitch = function_259d0(seed, __FILE__, __LINE__, (real)sound_class->pitch, (real)sound_class->pitch);
				playing->track_value = track_definition->value08;
				playing->field_8_4 = *seed;
				playing->looping_sound_index = looping_sound_index;
				playing->source = *source;
				playing->state = (char)state;
				playing->sound_class = sound->sound_class;
				playing->time = ((s_looping_sound_system *)g_4e6380)->time;
				playing->callbacks = &g_44a110;
				playing->fade_end_time = 0;
				playing->fade_start_time = 0;
				playing->chunk_index = NONE;
				memset(&playing->unknowna4, 0xff, sizeof(playing->unknowna4));
				playing->handle = NONE;
				s_looping_track_links *links = &playing->loop;
				links->track_index = (char)track_index;
				playing->loop.flags = 0;
				links->field_8_4 = track->field_8_4;
				links->permutations = track->permutations;
				links->next_sound_index = result;
				links->previous_sound_index = result;
				if (playing->state == 2 && (playback->flags & 0x2000))
					links->flags |= 1;
				if (definition->flags & 0x20)
				{
					function_2198f0(sound->controller_index)->function_219f60(1);
					links->controller_index = sound->controller_index;
					links->synch_state = NONE;
				}
				else
					links->controller_index = NONE;
				short chosen_range;
				if (pitch_range_index != NONE)
					chosen_range = (short)pitch_range_index;
				else
				{
					s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
					real lower = (real)bounds->lower;
					real pitch = ((real)bounds->upper - lower) * track->gain + playing->pitch + lower;
					chosen_range = function_218f50(playback, NONE, pitch);
				}
				dword permutations = looping_sound_get_permutations(playback, sound, definition, track_index, chosen_range, state == 2);
				short previous = (short)looping_sound_get_previous_permutation(definition, playback, chosen_range);
				short permutation = function_219110((s_set_ref *)playback, chosen_range, &permutations, previous, seed, NULL, false);
				looping_sound_set_permutations(sound, definition, playback, track_index, chosen_range, permutations, permutation);
				sound_playback_set_chunk(result, definition_index, chosen_range, permutation, 0);
				function_125e60(playing);
				looping_sound_link_sound(looping_sound_index, track_index, result);
				++sound->playing_sound_count;
			}
		}
	}
	return result;
}

// @retail 0x21b910
long function_21b910(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	long result = looping_sound_find_sound(looping_sound_index, definition_index, pitch_range_index, track_index);
	if (result == NONE)
		result = function_21b940(looping_sound_index, definition_index, pitch_range_index, track_index, state, seed);
	return result;
}

struct s_looping_pitch_bounds
{
	short unknown00;
	short minimum;
	short maximum;
	short natural_minimum;
	short natural_maximum;
};

struct s_looping_pitch_tables
{
	byte unknown00[0x1c];
	s_looping_pitch_bounds *bounds;
};

real function_12aff0(real a, real b, real c, bool flag);
long __stdcall function_2197b0(long curve, real gain, real scale);
long function_12a810(long sound_index);
real g_44a0f0 = 0.0f;

// @retail 0x219f80
long looping_sound_pitch_attenuation(s_looping_playback_definition const *definition, s_permutation_set const *arg_58ecd0, real pitch)
{
	long result = 0;
	if (definition->flags & 0x2000)
	{
		s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short const *)((byte const *)arg_58ecd0 + 2)];
		real lower = (real)bounds->natural_minimum;
		if (!(fabs(pitch - lower) < 0.0001f) && pitch < lower)
			result = function_2197b0(2, g_44a0f0, function_12aff0((real)bounds->minimum, lower, pitch, true));
		else
		{
			real upper = (real)bounds->natural_maximum;
			if (!(fabs(pitch - upper) < 0.0001f) && pitch > upper)
				result = function_2197b0(2, g_44a0f0, function_12aff0((real)bounds->maximum, upper, pitch, false));
		}
	}
	return result;
}

struct s_looping_promotion
{
	byte unknown00[0xa];
	word flags;
	byte unknown0c[0x5c - 0xc];
};

struct s_looping_promotion_table
{
	long count;
	s_looping_promotion *entries;
};

void function_126df0(short curve, long new_sound, long old_sound, real duration);

/* fades out every playing sound of a track's ring over a duration in seconds */
// score 0 (was 2): matches again (m3 lane 14 r205; the form is the last paragraph of this note). Earlier header:
// 2 (was 0): matched until 2026-11-24, when the ring's shared step became store-then-test (the user's trade:
// 0x21be20, 0x21b870 and 0x21b0e0 match with it). Left: the two reloads after the 0x12a810 call, ours the first index
// (`mov ecx, [esp + 0x24]`) then the count (`mov edx, [esp + 0x18]`), retail the count then the first index.
// M3 lane 14 r154 (reduced image with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; the three ring users MATCH at every
// run). Cause: the count and the first index both lose their registers across the call and are split around it; each
// split piece takes the next free candidate number, and the two reloads come out in piece-number order. The free
// numbers are those of values that died before allocation: the float constant and the duration, the fade's inlined
// index copy, the step's next-link value and the fade's element. With the old one-store step the next-link value
// stayed a value of its own, so the pieces were 14 for the first index and 12 for the count; with this step it is
// merged into the index and its number (21) is handed to the count ahead of 12. Three constants (NONE, zero and the
// 0xffff mask) are split ahead of the first index and take the first three free numbers; one of those more or less,
// one short-lived constant or float more or less, or the next-link number freed in another place would give
// retail's order. Forms on this step, 2 with the same piece numbers unless noted: the promotion pointer, the
// definition or the playing element unnamed 2/2/2; `short` promotion index 9 (287 B); the flags word named 2; the
// curve as a conditional expression 2, preset true and cleared under the flag 29; the definition index named 2; the
// element through the track view 2; the curve cast at the call 2; the index declared ahead of the iterator 2; a
// const promotion pointer 2; the promotion index unnamed 43; the duration copied to a local 2, read through its own
// address 2; the promotion accessor written out, with or without its table local 2/2; a named copy of the index for
// the fade call 2; the iterator built from a named copy of the first index 2; an early-return guard 2; the loop on
// the step's result with the body's index read from the iterator 2; `long` curve 44; the flag test as a shift and
// mask (four spellings), as `== 0` or through a bitfield member (two spellings) 2 each; no index local 2; the call or
// the lookup alone through `iterator.index` 2/2; the index declared in the loop body 2. In the index forms only the
// fade's index copy moves in the free order, never the next-link number. Later the same round: the curve converted
// into a named short for the call 2; the promotion index narrowed into a named short for the lookup 9 (287 B), with
// the named curve 9; the fade call's index or the looked-up index copied from the iterator inside the loop 2/2; the
// promotion byte named as a char and then widened 2 (each named copy moves one free number, the count's piece stays
// 21). The shared step with the wrap test in a bool ahead of the store, or with a copy of the index returned ahead of
// the count step: 2 with the same pieces (0x21be20 and 0x21b870 MATCH); the next link read through `long const &`
// (from the links pointer or straight from the lookup) 13/13 (0x21b870 7, 0x21be20 10); the compare written `first ==
// next` 3 (0x21b870 1, 0x21be20 1).
// Earlier rounds' forms on this step, moved here from the notes of 0x21be20 and 0x21b0e0 when those matched (in the
// first four paragraphs "this" is 0x21be20, in the last two "this body" is 0x21b0e0):
// M3 lane 6 r232 (h2m fast with 0x126df0, 0x12a810, 0x21bd00 and 0x21b870; control 24): the shared step spelled `index = next;
// if (next == first) index = NONE;` (one helper for all four users) gives this function MATCH and 0x21b870 MATCH, but 0x21bd00 2
// (its two latch reloads, count then first in retail, come out first then count). On that step, 0x21bd00's score: the step
// `index = NONE; if (next != first) index = next;` 64 (this 45, 0x21b870 33); 0x21bd00 without its duration pointer 2, with an
// early return 2, reading `iterator.index` in the body 2, without the guard 96; its parameter or the iterator's count or first
// field renamed to sort first or last 2 each; the step's two tests nested 2, `NONE != index` 2, `count = count + 1` 2; its body
// with the header lookup first 55, the curve written at the call 28, the playback lookup folded into the definition lookup 2;
// 0x126df0's fade-out half with `1000.0f * duration` 2, the curve and start stores swapped 4, the start and end stores
// swapped 4 (0x126df0 2 each); `__assume(first_sound_index != NONE)` inside 0x21bd00's guard 2; its guard as `NONE !=` 2; the
// iterator initialised count, index, first 4 (this 2, 0x21b870 2); the iterator laid out count, first, index or first, count,
// index 3/3 (this 2: only the count slot's displacements move, the reload order stays first then count). Restored.
// M3 lane 3 r300 (h2m fast with 0x126df0, 0x12a810, 0x21bd00 and 0x21b870; control 24). On round 232's shared step S1
// (`index = links->next; if (links->next == first) index = NONE;`: this MATCH, 0x21bd00 2, its count and first-index reloads
// after the fade-out call swapped), this / 0x21bd00: the compare written `first == next` 1/3; the step as an if/else (`== first`
// arm NONE) 24/MATCH; the stored field compared 47 (201 B)/71; a whole-sound pointer read twice 47 (208 B)/52; a copy of the
// index returned ahead of the count step MATCH/2; the wrap test in a bool ahead of the store MATCH/2; an early return in the
// stepped arm MATCH/2; `count++ > 0` 34/57; the index tested ahead of the count 4/6; the first field typed `dword` MATCH/2;
// iterator set-up orders index-first-count 2, index-count-first 2, count-first-index 4, first-count-index 4, a chained
// `index = first = ...` 2 (0x21bd00 each). 0x21bd00 bodies on S1: index declared first 2; the duration pointer inside the
// guard 2; iterator and index at function scope 2; `short curve` 28; the playing lookup through iterator.index 2; the curve
// test passed straight 28; the curve as `(flags & 0x400) == 0` 2; the call given `*reference` 2; `char` promotion index 10;
// the header as an if-set local 43; the playing lookup folded into the definition lookup 2; the promotion read at the
// curve 2; diagnostics 1-4 dead longs 2 each and 1-3 paren pairs on the curve 2 each (not a phase). 0x21b0e0 305 -> 418 on
// S1. LEAD, HELD (twin form): S1's step written out by hand in this body (`for (;;)` with the step, then `break` on NONE),
// the shared helper unchanged: this, 0x21bd00, 0x21b870, 0x126df0 and 0x12a810 all MATCH (check.py --fast too), 0x21b0e0
// 305 unchanged; not kept, a per-site spelling of the shared step.
// M3 lane 4 r255 (h2m fast with 0x21bd00, 0x21b870, 0x126df0 and 0x12a810; control 24). S1 re-measured: this MATCH,
// 0x21b870 MATCH, 0x21bd00 2 (only the latch's two reloads after the 0x12a810 call: retail the count `[esp+0x18]` then
// the first index from the parameter's home `[esp+0x24]`, ours the reverse), 0x21b0e0 305 -> 418 (so S1 alone also
// raises that user). On S1: the next index named first (`next = ...; index = next; if (next == first) ...`) 47 (201 B;
// 0x21bd00 71, 0x21b870 32); 0x21bd00's guard on the iterator's own first field after it is built 0x21bd00 77 (this and
// 0x21b870 MATCH); the count stepped first (`long count = iterator->count++; if (count > 0 && ...)`) 23 (213 B; 0x21bd00
// 51, 0x21b870 16). In 0x126df0 (file free this round) the fade-in gain as one conditional expression 37 (205 B;
// 0x126df0 15). Restored.
// M3 lane 4 r257 (h2m fast with 0x126df0, 0x12a810, 0x21bd00, 0x21b870 and 0x21b0e0; control 24). Measured ranking:
// the allocator colours the index ahead of the element, 166 against 144, and the first one coloured takes ESI. 120 of
// the index's 166 come from the shared step's stepped arm (five references to it in a block that touches six values:
// the mask and the multiply are done on the index itself); the element has 80 from the stores after the gain's join
// and 40 from the lookup block. On equal weight the element (created later) would go first, so 22 more for the
// element or 22 less for the index is the whole difference; one more value referenced in the post-join block would
// give exactly 164 each. The store-then-overwrite step gives the index 98 (three references in the stepped arm, the
// lookup done on a copy), which is why this function matches with it. On that step 0x21bd00's two rows are a
// scheduling tie: its two latch reloads have equal height and come out in the order of their split pieces' numbers;
// with main's step the count's piece takes the lower free number, with the other step the first index's does
// (main's next-link temporary keeps one number busy that the other step frees), and no spelling below moves that.
// Forms: the store-then-overwrite step with the lookup written without the by-value helper MATCH (0x21bd00 2, same
// code as with the helper), main's step with it 24; on the store-then-overwrite step, 0x21bd00's body with the
// promotion index unnamed 43, the promotion-table accessor written out without its table local 2, a for loop whose init and
// step are the next call 116 (318 B), an endless loop with its own exit 2, a do-while around a guarded body 2, no
// index local outside the loop (a body copy of iterator.index) 2. Main's conditional step with no links local 54
// (207 B; 0x21bd00 71, 0x21b870 32), with a named next link 54 (same code), with a whole-sound pointer 46 (208 B;
// 0x21bd00 52, 0x21b870 8, 0x21b0e0 418), the compare written `first != next` 24 (0x21bd00 1, 0x21b870 1), a named
// next link and no links local 54. 0x21b0e0 with the store-then-overwrite step: 418, aligned rows 167 -> 153. Restored.
// M3 lane 3 r293 (h2m fast with round 139's sixteen addresses; control 305). With the file's one ring step (the second
// step spelling is a held twin), round 139's natural parts alone: the sounds array by memset 335; the request's view at
// 0xa0 305 (frame 0x12c); the pitch through a bounds pointer and `lower` 304; a count local per pitch-range for-init 368;
// the active bit at each use 442; the char NONE store 426 (1907 B); memset + 0xa0 335, + lower 410, + counts and the bit
// 442, + the char store 331 (frame 0x128, first +0x39). The shared step itself respelled (`index = next; if (next ==
// first) index = NONE;`, all four users): 0x21be20 MATCH, 0x21b870 MATCH, 0x21bd00 2 (its latch reloads count and first
// in the other order), this body 418, with the natural parts 268 (1907 B), 311 without the char store. 0x21bd00's two
// reloads on that step, 2 unless noted: the iterator's fields in the five other orders 3/2/3/3/3, `0 < count`,
// `++count`, `count += 1`, the compare written `first == next` 3, a named next 71, the initialiser in three other orders
// 2/4/2, and three placements of its own locals: none restores its order.
// M3 lane 5 r238 (h2m fast with 0x21bd00, 0x21be20, 0x21b870, 0x21b940, 0x126df0, 0x128020 and 0x125b40; control 305).
// The blocker is still the shared ring step: written `index = next; if (next == first) index = NONE;` it gives 0x21be20
// MATCH, 0x21b870 MATCH, this body 418 and matched 0x21bd00 2 (its latch reloads the first index and then the count,
// retail the count and then the first index). 0x21bd00 on that step, all 2 (same code): without its address-of line,
// with an early-return guard, the existing sound_class_definition_get accessor fed a named long index
// (fed the char read directly 43), no index local (`iterator.index` at both uses), no `__stdcall` keyword; the permuter
// cannot search it (its reduced image reads 79 for the full image's 2). The step as `index = NONE; if (next != first)
// index = next;` 452 here (1939 B; 0x21b870 33, 0x21bd00 64, 0x21be20 45). Lane 14 r139's recipe rebuilt on this file
// with the shared step: 455 (1939 B; aligned 103 exact / 18 register-masked); on it the ring walk with no index local
// (`while (track_sound_iterator_next(&iterator) != NONE)` and `iterator.index` at both uses) 295 at retail's 1923 B and
// 535 instructions (aligned 97 / 14: the walk and the approach block are then retail's but for the index in EAX for
// ECX); with the entry looked up at each use too 358 / 428; the four setup statements in all 24 orders on that form
// 295..307, none with the mask store ahead of the gains. Not kept: the recipe is a stack of match-only forms.
// M3 lane 3 r308 (h2m fast with 0x126df0 and 0x12a810; this body reads 87 without them). The two reloads tie in the
// scheduler (equal height and successors) and follow their split pieces' numbers. The split pass takes NONE, zero and
// the 0xffff mask, then the first index, then the count, and hands out free numbers in the order 4, 19, 15, 14, 21,
// 12, 22 (19 and 15 are the duration and the 1000.0f constant). So the first index gets 14 and the count 21. One
// split value more or fewer below the count, or one float or dead value more or fewer ahead of 14, would give
// retail's order. Forms, 2 unless given: the definition through the existing sound_definition_get 2 (same code), with
// the playing element unnamed 2, with no index local (`long index = iterator.index;` in the body) 2; the promotion lookup
// through the out-of-line 0x221810 116 (236 B, a call); `long index = NONE;` 2 (removed before allocation).
// M3 lane 4 r261 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810 and 0x21b0e0; control 2). The allocator's
// split pass: the integer candidates numbered below the first index are the NONE, zero, 0xffff and 0x80 constants; the
// pieces draw numbers in candidate order from the freed list 4, 19, 15, 14, 21, 12, 22 (19 and 15 are the float
// duration and 1000.0f), the 0x80 constant draws none, so the first index gets 14 and the count 21. Forms, 2 unless
// given: 0x126df0's fade-out arm with a named `long milliseconds` 2 (0x126df0 MATCH); 0x126df0 with one sound pointer
// declared at its top for both arms 2; its fade-out gain named ahead of the lookup 64, the lookup after the gain call
// 64 (0x126df0 45 each); one milliseconds local at 0x126df0's top for both arms 2 (0x126df0 52, 0x21be20 63); the
// definition through sound_definition_get with its promotion_index field 2 (same code). Diagnostics: the call's
// duration `* 1.0f` 2, `* 2.0f` 26 (294 B), `(real)(double)duration` 2. All restored.
// M3 lane 3 r310 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; control 2). The integer pieces draw from
// the numbers no integer candidate holds: the dropped AND-1 constant of the curve test (4), the two float
// loop-invariant loads (19 the 1000.0f constant, 15 the duration), then 14, 21, 12, 22. 1000.0f as a file-scope named
// constant in 0x126df0 2 (same pieces: it folds); the iterator set-up as the for-init 2. The ring step as one
// conditional expression (`index = next == first ? NONE : next`, either compare) gives this function MATCH and
// 0x21b870 MATCH but 0x21be20 24 (its index and element pointer swap ESI and EDI: the allocator ranks the index 166
// against the element's 144, 120 of it from five index references in the stepped block; a forced-ranking search
// gives a byte match with the index at 143). On that step: a named next with no links local 71 (0x21be20 54,
// 0x21b870 32), as an if/else 71, with the links local kept 71; `first == next` 1 (0x21b870 1, 0x21be20 24); the
// if/else step re-measured 0 (0x21be20 24); 0x21be20's element named ahead of its state test 24, its state test as
// an early `continue` 24; 0x126df0's fade-in end time named 24. 0x21be20 needs one more candidate referenced in its
// post-join store block (164 each, the element then wins the tie) or 22 fewer index points. All restored.
// M3 lane 1 r170 (h2m fast with 0x21be20, 0x21b870, 0x126df0, 0x12a810 and 0x21b0e0; control 2; 0x126df0's file was held
// by another lane, so only this body was respelled): the curve as `(flags & 0x400) != 0x400` 22 (293 B); const
// definition and promotion pointers 2 (same code); a `dword` index 85 (298 B); the curve as `== 0 ? true : false` 2
// (same code); the definition looked up by `(word)` index 49. By the free-number reading above, the order flips if the
// curve's dropped AND-1 constant or the fade's index copy were not freed ahead of the first index.
// M3 lane 7 r232 (h2m fast with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; control 2). The two reloads are an equal
// height tie in the post-call block and come out in code-generation order (first index, then count). The split pass
// draws pieces for NONE, zero, 0xffff, the first index, the count, then the two hoisted global loads; the 0x80 constant
// draws none. Forms: const-qualified parameters 2; the curve as a `short` from `? 0 : 1` 28; the promotion index named
// `class_index` 2; the ring index named `sound_index` 2; the curve as `(~flags & 0x400) != 0` 4. Diagnostic: five, six or
// seven dead longs 2 each (no symbol-count phase).
// M3 lane 3 r316 (fast screen with 0x21be20, 0x21b870 and 0x126df0, MATCH each time; control 2). The split pass draws
// pieces in candidate order (NONE, zero, 0xffff, the 0x80 constant drawing none, the first index, the count) from a free
// list topped by the dropped AND-1 constant and the two float loads, then the last two numbers freed before allocation
// (14, then 21); the reloads follow the pieces, so retail's order needs the fourth entry above the fifth. Forms: `short
// curve` 28 and the curve passed straight 28 (both listed, re-measured); a const playing element 2; the iterator as an
// aggregate initialiser `{ first, first, 0 }` 2 (first index 15, count 21); the walk on the step's result with
// `iterator.index` at both uses 2 (15/21); the duration copied to a local at the call 2; 0x126df0's parameters named
// `new_sound`/`old_sound` 2; the playing element named `sound` 2. All restored.
// M3 lane 6 r252 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2). The second
// split pass splits NONE, zero, 0xffff, the 0x80 constant (no piece), the first index, the count and the two table
// globals, in that order. Forms: the curve in a `byte` local 2; `bool const curve` 2; the promotion index passed without
// its `(short)` cast 2 (same code each); the iterator built ahead of the guard 77; diagnostic: the lookup chain in an
// inline helper returning the curve 161 (191 B). All restored.
// M3 lane 12 r198 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2): an unread
// trailing `long` parameter passed 0 at both calls 2 (0x21a250 597 unchanged), the same parameter leading 2; the promotion byte as a typed `char`
// field at +2 of the playback definition (0x21c400 MATCH) 2, the same field passed straight to the class lookup 43;
// the curve as `!TEST_FIELD_BIT((flags >> 10) & 1)` 2 and `!TEST_FIELD_BIT(flags & 0x400)` 2. The split list read
// again: free numbers 4, 19, 15, 14, 21, 12, 22, pieces for NONE, zero, 0xffff, then the first index (14) and the
// count (21); one free number or one split constant ahead of them more or fewer gives retail's order. All restored.
// M3 lane 5 r257 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). The split
// pass marks the 0x80 constant of the flag set too, but it draws no piece (it is referenced only in the store block);
// so the pieces stay NONE, zero, 0xffff, first index, count. Forms, 2 each (same code): the iterator laid out index,
// first, count (the count keeps its slot); `register` on the walk's index; the curve as `(bool)(~(flags >> 10) & 1)`;
// the playing element declared at the guard's scope and assigned in the loop; all five loop-body locals declared at
// the guard's scope and assigned in the loop. All restored.
// M3 lane 8 r250 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2). Reading of the
// split pass: the pieces are handed out in candidate order from a free list whose fourth and fifth entries are the last
// two values freed before allocation, the inlined fade's index-parameter copy (freed last) and the step's next-link
// value (freed just before it); the first index takes the fourth, the count the fifth (21, the next link) in every
// natural form, so retail's order needs the copy numbered above the next link. Forms, 2 unless given (first index /
// count pieces): the playing element through the existing track_sound_get 2 (14/21; the count renumbered); the
// definition through sound_definition_get with the record's promotion_index field 43, through sound_definition_get
// with the char read 2; the fade given `iterator.index` 2 (15/21); the walk on the step's result with the index read
// from the iterator in the body 2 (15/21); all 22 combinations of those four 2 or 43, the count 21 in each; the
// duration through a `real const *` to the parameter 2 (13/21); the curve as `== 0 ? true : false` 2; the definition
// index as `(word)` 49; in 0x126df0's fade-out arm (MATCH each) the gain, the milliseconds or the index in a named
// local 2 each (removed before numbering, like every named copy here). Diagnostics, reverted at once: a volatile read
// of the duration at the call 49 (298 B; first index 21, count 11: the copy is then numbered above the next link);
// `duration + 0.0f` 2 (folded; 13/21); an unrelated volatile local 19 (numbering unchanged, 14/21); a second fade call
// with NONE for both sounds 2 (folds; 13/21). Restored.
// M3 lane 12 r202 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2; first index /
// count pieces): the promotion index as a `char` local passed straight to the lookup 10 (14/21, code changes at +0xc);
// the curve as a `short` set by `(flags & 0x400) ? 0 : 1` 28 (15/21); the guard as an early return 2 (14/21); the
// playing element unnamed, its definition index read inline 2 (14/21); the curve passed with a `(short)` cast 2 (14/21).
// Split reading: the second split pass marks three constants, an unpieced one (the 0x80 constant), the first index, the
// count and two others; any one-step shift ahead of the first index (one float split fewer, one constant piece fewer,
// or the 0x80 constant drawing a piece) gives retail's order. All restored.
// M3 lane 14 r171 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810, 0x21b0e0 and 0x127e20, MATCH each run; control
// 2): the promotion index bound as `long const &` to its widened read 2; the curve bound as `bool const &` 14; the
// playing, definition, promotion and curve lookups in an inner block that leaves only the curve live at the call 2;
// the playback's definition index bound as `long const &` and used for the definition lookup 2; the index declared
// ahead of the iterator with the loop test written `NONE != (index = ...)` 2. All restored.
// M3 lane 11 r184 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2): the two
// loop pieces are the uncoloured first index and count, reloaded at the latch in piece order. Forms, 2 each (same
// code): `__assume(index != NONE)` at the loop body's top; the fade's duration through a `real const &` bound at the
// guard; the walk's index declared `= NONE`; the iterator built in a `for` initialiser with the step in its test; the
// playback definition pointer const-qualified. Body unchanged.
// M3 lane 8 r255 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). A
// forced-ranking search over the scheduler gives a byte match with one decision: the count's latch reload raised from
// height 2 to 3 (or the first index's lowered from 2 to 1); the two reloads tie at height 2 and come out in node
// order. The conditional ring step re-measured: this MATCH, 0x21b870 MATCH, 0x21be20 24 (its index ranks 158 against
// the element's 152: +120 from the stepped block, the element +84 from the post-join store block with seven
// candidates referenced, so one more candidate there would give 164 against 156; 0x21b0e0 not re-measured). On that
// step 0x21be20's state test through track_sound_get 24, that pointer named 24, the walk as a `for` with the set-up in
// its initialiser 24, the loop on the step's result with `iterator.index` at both uses 24, a body copy of
// `iterator.index` 24. On main's step: the promotion flags' bit 10 as a one-bit field overlaying the flags word, read
// `!field` 2, through TEST_FIELD_BIT 2, as `field ? false : true` 2, as `field == 0` 2 (same code each); the promotion
// index as a `short` local passed straight 9 (287 B). Restored.
// M3 lane 13 r176 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run unless noted; control 2).
// Split pass re-read: it marks NONE, zero, 0xffff, the 0x80 constant (no piece), the first index, the count and two
// globals and draws pieces from the free list 4, 19, 15, 14, 21, 12, 22, where 4 is the single-block AND-1 constant
// (dropped after the first pass), 19 and 15 the two float loop-invariant loads (freed by the float pass) and the rest
// values removed before allocation; the first index draws the fourth and the count the fifth. Forms: the curve preset
// true and cleared by an `if` 29 (listed, re-measured); the fade's index through a `(long)(dword)` round trip 2; the
// curve from the flags word's high byte (`& 4`) 28; the curve declared with the iterator and assigned in the loop 2;
// the duration in a `real const` local in the guard 2; the fade's NONE as `(short)NONE` 2; the walk as a first step,
// an `if` and a do-while on the step 116 (318 B); in 0x126df0's fade-out arm the flag bit set directly 8 (0x126df0 6),
// an early `return` for NONE 2, the flags address in a named pointer 2, the gain in a named local 2, the end-time
// store ahead of the start-time store 4 (0x126df0 2), the time through a double product 13 (0x126df0 9). Diagnostic
// (reverted): a file-local identity inline around each of twelve values (the fade's four arguments, the playing
// lookup's index, the promotion index, the set-up's first index, the guard, the three looked-up pointers and a doubled
// identity on the fade's index) 2 each, same code, so a by-value inline copy is gone before the allocator numbers
// anything. Body unchanged.
// M3 lane 5 r266 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). Split pass
// re-read: the pieces go NONE 4, zero 19, 0xffff 15, first index 14, count 21, from the free numbers 4, 19, 15, 14, 21,
// 12, 22; four numbers lie above the next link's 21 (the dropped AND-1 constant, the two float loads and the fade's
// index copy) and three constants draw ahead of the first index, so one number fewer or more above 21, or one piece
// more between the first index and the count, gives retail's order. Forms: the fade-out half of 0x126df0 written in
// place on the loop's element (no index copy), with the flag through 0xbfe40, 32 (first difference +0xc: the element
// and the table global trade registers), with the flag as `|= 0x80` 34, through this file's own view of the element as
// the track restart code below writes it 16 (first difference +0xbb); three more unread long parameters after the
// first index, passed at both calls, 2 (same code: unread parameters get no number); the walk's index as a `long &`
// bound to the iterator's index with the loop on the step's result 2 (same code). All restored.
// M3 lane 1 r189 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). Split pass
// as before (first index piece 14, count 21). Forms: the iterator declared at the function's top and built in the guard
// 2; the promotion entry's flag word read through the table's typed entries (header lookup in place) 2; the walk as a `for`
// with the step as its initialiser and increment 116 (318 B); the promotion index and the curve unnamed 45; the
// playing element unnamed with the promotion byte passed straight 43; the loop on the step's result with the index
// read once from the iterator and the curve passed straight 28. All restored.
// M3 lane 2 r192 (fast screen with 0x21be20, 0x21b870, 0x21b0e0, 0x126df0, 0x12a810, 0x128020, 0x1257b0 and 0x126360,
// MATCH each run unless given; control 2). Split pass re-read with the fade's flag set respelled: the number the first
// index draws (14) belongs to the inlined word setter's pointer parameter (the address of the sound's flags word), not
// to a copy of the fade's index. It leaves the list when the fade sets the flag without the setter, and comes back as
// 13 when a named pointer or a member's object pointer carries the address. Every such pointer is a symbol, numbered
// below the step's next-link temporary (21) and freed after it, so the first index always draws the lower number. With
// the flag set as a field store in place the address is a late temporary numbered above the next link and the two
// reloads come out in retail's order (first index 21, count 20), but that store no longer waits for the fade's four
// stores and is emitted ahead of them (retail keeps it last, as the setter's pointer store does). Forms, 0x21bd00 2
// with the same code unless given: an unread fifth parameter on 0x126df0 at each of the five positions (long), and a
// trailing bool, real and long passed NONE; the ring iterator's two helpers as members of the iterator defined in its
// body, as members defined after it, with reference parameters, as `__forceinline`, as plain `inline`; in 0x126df0 the
// flag as `sound->fading = true` in both arms 8 (0x126df0 11, 0x21be20 5, 0x1257b0 7), in the fade-out arm 8
// (0x126df0 6, 0x1257b0 7), in the fade-in arm 2 (0x126df0 5, 0x21be20 5), as `sound->flags |= 0x80` in both 8
// (0x126df0 11, 0x21be20 5, 0x1257b0 7), as `sound->fading = 1` in both 8 (same code as `true`); the setter 0xbfe40
// with a plain `if (value)` 2 (0xbfe40 18, 0x1c35f0 21), with the value read through `bool const &` 2, without its two
// `(word)` casts 2 (plain test: 0xbfe40 18, 0x1c35f0 21; with the address read: all MATCH), with the mask in a named
// word 2 (0xbfe40 11, 0x1c35f0 10); the fade's flag through that file's own three-parameter inline setter in both
// arms, the fade-out arm or the fade-in arm 2; the flag as a one-bit field store through that file's pointer view of
// the flags word (the view given the bit), the pointer named at the arm's top, fade-out arm or both 2 (first index 13,
// count 21), with the cast written at the store 8 (fade-out arm: 0x126df0 6, 0x1257b0 7; both: 0x126df0 11, 0x21be20
// 5, 0x1257b0 7); the flags address in a named `word *` handed to the setter, declared at the arm's top, at the call,
// or in both arms 2 (13/21); the setter as a member of a one-word flags record called on the flags word, fade-out arm
// or both 2 (13/21; diagnostic). All restored; body unchanged. Next: a setter whose pointer is a compiler temporary
// rather than a symbol (so it numbers above the next link) while its store still waits for the earlier stores, or one
// more value freed between the pointer and the next link.
// M3 lane 2 r193 (fast screen with 0x21be20, 0x21b870 and 0x21b0e0, MATCH each run; control 2; 0x126df0's file was held
// by another lane, so only this body was respelled, looking for a pointer value in the loop body numbered above the next
// link): the curve through a file-local inline taking the flags word's address and the mask 2; the definition looked up
// through a file-local inline taking the address of the playback's definition index 2; the promotion flags bound by
// `word const &` 2; the promotion flags through a `word const *` local 2; a pointer to the iterator passed to both ring
// helpers 2 (all five the same code: the pointer parameters and locals are gone before the split pass, unlike the
// inlined setter's). Body unchanged.
// M3 lane 1 r209 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810, 0xbfe40 and 0x1c35f0, MATCH each run unless
// given; control 2; 0x126df0's file was held by another lane): the first index read once through its own address for
// the iterator set-up 2; the playing element bound by const reference 2 (both the same code); in 0xbfe40 (inlined
// here through the fade) one conditional store expression 2 (0xbfe40 19, 0x1c35f0 10), the arms swapped on the negated
// value 2 (0xbfe40 6), the flags read into a word local and stored back once 26 (297 B; 0x126df0 53, 0x21be20 35,
// 0xbfe40 33, 0x1c35f0 65). All restored; body unchanged.
// M3 lane 3 r355 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2): the curve
// as `word` 28 (first difference +0xc), as `char` 3 (movsx for movzx at the curve's widening, the two reloads
// unchanged); the walk's index declared after the iterator's set-up 2; the masked flag named as a word ahead of the
// curve 2; the definition as a raw byte pointer with the promotion byte read at +2 2 (the same code each). Body
// unchanged.
// M3 lane 8 r280 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run, and 0x21b0e0, which
// now matches too; control 2; split pass as before: first index piece 14, count 21). Forms: in 0x126df0's fade-in arm
// (the constant NONE arm here) the index copied into a named local for the lookup and the gain call 2 (same code);
// the duration converted once at 0x126df0's top into a named real used by both arms 2 (0x126df0 45, 0x21be20 46);
// diagnostic, reverted: 0xbfe40's bit argument read through its own address 2 (0xbfe40 16, 0x1c35f0 11); the
// fade-out arm's flag set ahead of its curve and time stores 7 (0x126df0 5); the shared step's links pointer
// const-qualified 2 (same code, all four users MATCH). All restored; body unchanged.
// M3 lane 14 r205 (fast screen with 0x126df0, 0x21be20, 0x21b870 and 0x12a810, MATCH each run unless given; control
// 2). Split pass read again: when the table global takes EBP, eight uncoloured candidates are marked for splitting in
// number order (NONE, zero, 0xffff, the 0x80 constant drawing no piece, the first index, the count and two more); the
// pieces draw 4, 19, 15, 14, 21, 12, 22, so retail's order needs the first index and the count in the third and fourth
// places (one constant fewer in the set) or the fifth and sixth (one piece more ahead of them). The zero constant's
// uses are the shared step's count and the definition accessor's NULL arm; NONE's and 0xffff's are the shared step, the
// lookup macros and 0x126df0's fade, none in a spelling of this body's own. Forms: 0x126df0's fade-out setter given a
// fresh lookup of the element's flags word 88 (297 B; 0x126df0 79); re-measured: the lookups in a nested block that
// assigns the curve 2, the duration in a `real const` local at the top 2, the flags pointer named between the fade-out
// arm's stores 2, the curve passed straight as `== 0` 28. Then five forms not in this note: the playback array read
// into a local ahead of the walk 90 (298 B), with the tag-instance table local below as well 90; the tag instance
// named before the definition's cast 2; the instance by pointer arithmetic 2 (same code each); the tag-instance table
// read into a local ahead of the walk (`instances = g_4e3b44`, indexed in the body): MATCH, with 0x126df0, 0x21be20,
// 0x21b870 and 0x12a810 MATCH (fast check and plain check the same). Why: the named local takes number 7, after the
// first index, and is folded into the global's load before allocation, so its freed number is the fifth in the free
// list in place of the next link's; the pieces draw 4, 20, 16, 15, 7, 22, 13, the count's piece (7) now sorts below
// the first index's (15), and the two latch reloads come out count first, as retail's. Kept: a named local.
// @retail 0x21bd00
void __stdcall looping_sound_fade_out(real duration, long first_sound_index)
{
	if (first_sound_index != NONE)
	{
		s_track_sound_iterator iterator;
		long index;
		s_tag_instance *instances = g_4e3b44;
		track_sound_iterator_new(&iterator, first_sound_index);
		while ((index = track_sound_iterator_next(&iterator)) != NONE)
		{
			s_sound_playback *playing = SOUND_PLAYBACK_GET(index);
			s_looping_playback_definition *definition = (s_looping_playback_definition *)instances[playing->definition_index & 0xffff].bytes;
			long promotion_index = (char)definition->unknown02[0];
			s_looping_promotion *promotion = (s_looping_promotion *)sound_class_definition_get((short)promotion_index);
			bool curve = !(promotion->flags & 0x400);
			function_126df0(curve, NONE, index, duration);
		}
	}
}

// Matches (2026-11-24) with the ring step stored and then tested; with one conditional store the index and the
// element pointer take ESI and EDI the other way round (24).
// @retail 0x21be20
void looping_sound_fade_in(long first_sound_index, short curve, real duration)
{
	if (first_sound_index != NONE)
	{
		s_track_sound_iterator iterator;
		long index;
		track_sound_iterator_new(&iterator, first_sound_index);
		while ((index = track_sound_iterator_next(&iterator)) != NONE)
		{
			if (SOUND_PLAYBACK_GET(index)->state == 2)
				function_126df0(curve, index, NONE, duration);
		}
	}
}

/* a detail sound's random offset: a random distance along a random yaw and pitch */
// @retail 0x21ce60
void function_21ce60(s_type_a82d9f const *detail, vector3f *offset)
{
	real distance = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->distance_lower, detail->distance_upper);
	if (distance != 0.f)
	{
		real pitch = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->pitch_lower, detail->pitch_upper);
		real yaw = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->yaw_lower, detail->yaw_upper);
		direction_from_angles(offset, yaw, pitch);
		vector3f_scale(offset, distance, offset);
	}
	else
		*offset = *g_4687a4;
}

struct s_looping_detail_request
{
	long flags;
	long mode;
	long type;
	s_type_99c531 source;
	long looping_sound_index;
	long unknown54;
	s_sound_source_callbacks const *callbacks;
	vector3f offset;
	byte unknown68[0x8c - 0x68];
	short tracking_data_size;
	byte unknown8e[0xa0 - 0x8e];
};

// MiniMax I (11-16): no new form, no lower score (110): retail calls the first-player query 0x14dde0 out of
// line where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied
// into the request after the 0x21bfb0 call where this build writes the request's storage directly; the query's
// declaration lives in another file this lane may not edit.
// MiniMax E (11-16): no new form, no lower score (110): retail calls the first-player query 0x14dde0 out of line
// where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied
// into the request after the 0x21bfb0 call where this build writes the request's storage directly (that arm
// measures 134); the query's body sits in a file this lane may not edit. The source permuter refuses to search
// this function: on the reduced image the original reads 117 differing instructions against the full build's
// 110, so its fast search is invalid here and only a full-build search would do, which does not fit the time
// budget.
// MiniMax S (11-16): matches (was 110): the audible arm holds the offset in the stack temporary and copies
// it into the request after the 0x21bfb0 call, the first-player query stays out of line as retail's 0x14dde0
// (the redundant second test on the audible byte is what keeps the query from being expanded), the camera
// lookup comes before the audible byte is set again, and the copy into the request sits after the flags, index
// and callbacks stores with the result flag set last.
// score 110 (was 110): frame 0xc and entry copy agree; audible offset uses request storage
// instead of retail's temporary/copy, and the first-player query still expands.
// MiniMax E (11-14): no new form, no lower score (110, was 110): retail calls the first-player query out of line
// where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied into the
// request after the 0x21bfb0 call; that arm measures 127 to 134. The query's declaration is in another file.
// MiniMax B (11-12): no new form, no lower score (110, was 110): retail calls the first-player query 0x14dde0 out of
// line where this build expands it, and retail's audible arm keeps the offset in a stack temporary that is copied into
// the request after the 0x21bfb0 call (that arm scores 127-134). Marking the query noinline gives 25 at 509 bytes but
// costs three matched callers, and the declaration of the query is not ours to change.
// MiniMax I (11-09): no new form, no lower score (110); retail calls the first-player query out of line where our
// build expands it, and retail's audible arm keeps the offset in a stack temporary that is copied into the request
// after the 0x21bfb0 call (that form scores 127-130, worse than the kept 110).
// MiniMax S (11-06): no new form, no lower score: the source copy is still scheduled differently from retail's and the first-player query is still expanded instead of called; the frame and the entry copy agree.
// MiniMax S (11-06): no new form, no lower score: the source copy is still scheduled differently from retail's and the first-player query is still expanded instead of called; the frame and the entry copy agree.
// Lane 14 r57 (plain): the audible arm through a local offset copied into the request after the 0x21bfb0 call
// (retail's [esp+0x10] temporary; the arm is then retail's but for detail held in EDI) 130 at 534 bytes, with the
// copy after the callbacks 127, the offset declared once at the top for both arms 127, `result = true` last 132,
// a definition-index local for the lookup and the call 159. Diagnostic: noinline on this file's declaration of
// the query leaves it inlined (127). The query's expansion still costs the else arm 26 bytes.
// Round 28 (lane G): what still differs is the first-player query: retail calls 0x14dde0 out of line
// and our build inlines it, and the audible arm's detail then stays in EDI where retail reloads it;
// the rest of the body is retail's. The out-of-line forms are the implied-test ones the 2026-10-30
// ruling rejects, so the body stands.
// Round 8: the first-player query stays inlined whatever the else arm's shape: the next-player step
// through the out-of-line 0x14de10 (diagnostic) 97 with the query still inlined; the skip loop as a
// for, `while (skip-- > 0)`, an inverted count test and a guarded do-while all unchanged (154 fast).
// Shared offset 170f; direct source 192f; memcpy 170f; tag first 192f; mode arms/type last 168f;
// offset publication last 167f; camera-position receiver 169f. Fast control 170, result first 154f/138 plain.
// Round 178: native short selection/count/both and unsigned selection 146/140/147/146;
// shared position add 138, with native count 140; preparation noinline/inline 138/138.
// Original body and interfaces restored; source-copy scheduling and first-player expansion remain.
// Round 396: result initialization after copy/clear/mode 154/154/176; success-default 183;
// admission result 186; result homes prepared/request_ready/success 138 each.
// Existing first-player query noinline 25 at 509/508, plain; rejected for three matched-caller losses.
// Round 398: input-source pointer/reference/value/const-value 157/157/194/194;
// const pool receiver with source pointer 157; direct destination with input pointer/value/const-value
// 188/184/184. Original complete source observations and body restored.
// Round 186: caller-only query noinline/inline 138/138; mode predicate 138;
// destination after copy/reference 138/138; offset workspace name 138;
// caller noinline with later destination 138; mode with later destination 138.
// Round 77: a noinline first-player query plus a header copy for its three inlining callers matched,
// but DECOMPILING.md rules out added noinline, so it was reverted; mode before type, audible stores in
// struct order, vector3f_add for the position and the camera taken first in the else arm 133 (under the
// keep bar, restored).
// Round 166: a third conditional level above the query keeps it out of line (LTCG's static profile counts
// tests the optimizer later drops): `else if (sound->source.audible != 1)` 25 at 509/508, and with round 77's
// three forms a byte match, not kept (the test is implied by the `if` above). Plain else with the struct-order
// stores, vector3f_add and the camera first 133 (under the keep bar); vector3f_add alone 138, kept.
// Round 108 (plain checks): player count read before the audible test with `else if (player_count > 0)` 153;
// the skip loop as a for with the query in its init 138; the arms swapped (`!= 1` first) 155; camera fetched
// before the audible store alone 139 (535 bytes); then-arm stores in struct order alone 136. The query stays
// inlined in all five. Original body restored.
// Round 319: Enclosing player-count lifetime with test-produced result, inactive-first
// arm and native publication-order subsets 165/210/173/208/164/210/172/208
// (reduced control 141, full 138). All restored; query expansion remains.
// Lane 17 round 5 (plain): out-of-line 0x14de10 for the skip step 97 at 495 bytes (retail inlines that step; not
// kept); counted-up skip loop 138; camera looked up at each use 157; flags before result in the else arm 138;
// type before the source clear 137; mode before type 134 (prefix exact to +0x7c); with it, detail address taken
// 134 (diagnostic); offset copy after the callbacks 132, between flags and index 133; with that, the position sum as
// offset + camera 132 (retail's operand order); with that, size before flags 132, result before the request stores
// 127 (kept: mode before type, offset after callbacks, offset + camera, result first), audible after the camera 133.
// Lane 5 round 113 (previous note 127, was 138; fast with 0x21b0e0, agrees with plain): the existing
// sound_definition_get with the named type field 127 (same code); the mode as `!definition[4] ? 2 : 0` 127 (same code);
// the else arm as `else if (count > 0)` reading the count in the condition 129; a short skip 137; the query called
// before the random draw 137 (still inlined); a colder call site in 0x21b0e0 (diagnostic, folded pointer tests) 127:
// the caller's site does not decide the query's inlining here.
// Lane 10 round 34 (fast): count through a table pointer local 139; camera after the offset call 152; skip loop as a
// counted for 139; result set before the random draw 197; diagnostic: a real extra test on the count makes the query
// a call (124 with the extra compare), so the cause is still the call site's static frequency.
// Round 254: Reduced common finalization with unavailable-player/completed-request exit and
// bool/byte/char/long result carriers 139/168/168/185/139/168/168/185. All restored.
// Lane 9 round 67 (from 127; fast alone with 0x21cc60 controls 139 at 543 bytes, the reduced image differs from the
// one built with 0x21b0e0): the existing 0x20b100 for the draw 127 plain (inlined to the same code); the count read
// at each use 141 fast; the draw through _random with file and line 139 fast (same code); `player_count != 0` 139 fast;
// `while (skip != 0)` 139 fast. The query stays inlined in all five. Diagnostic: an extra inlined vector add in the
// audible arm leaves it inlined too (607 bytes), so it is the call site's static frequency, not an inline budget.
// Round 48 (m3 lane 11, plain): the file is already /Ob1 and 0x11b350 (an /Ob1 file) inlines the query in retail,
// so the caller's flags are not the lever. The player count through a small inline accessor (one more inlined call
// site) 127; the audible test through a named bool 127; the test as a two-arm switch on the mode field 164 (540
// bytes, query still inlined); accessor and bool together 127; the accessor returning short into a short count 129.
// Lane 18 round 17 (an LTCG link of this file's generated unit, 85 objects, equal to the full listing): the skip
// loop as `while (skip-- != 0)` 127; the count test `!= 0` 127; `player` declared before the draw 127 (all three
// identical, the query stays inlined); the skip as the for's own counter harness 121 against the control's 110
// (533 bytes); `result = true` at the arm's top harness 177. The query's body (0x14dde0) sits in a file another
// lane holds this round, so its inline cost was not tried from the callee side.
// Round 128 (m3 lane 6, plain): retail calls 0x14dde0 from seven sites (0x1132f0, 0x125b40, 0x1391ed, 0x1df3e0,
// 0x219ed0, 0x240820 and this one) and inlines it at four (0x11b350, 0x13c250, 0x15c150, 0x225730); only this
// site differs. 0x14dde0's body as `return local_player_next_inline(NONE);` (same bytes, larger before folding)
// 127, every caller unchanged; the count test as `>= 1` 128, as `!= 0` (diagnostic) 127, the query still
// inlined; the definition index named once for the lookup and the audible arm's call 159; the camera position
// as one pointer local for the add and 0x11bed0 125 (two points, not kept).
// Round 226: caller/helper expanded control 127 (narrow control 139); native flag 127, offset setter
// 151, flag/offset 151, velocity setter 132, flag/velocity 132, both setters 156, all three 156,
// shared word flag writer 127. Original body restored; query expansion and detail retention remain.
// Round 48 (m3 lane 11, plain): the file is already /Ob1 and 0x11b350 (an /Ob1 file) inlines the query in retail,
// so the caller's flags are not the lever. The player count through a small inline accessor (one more inlined call
// site) 127; the audible test through a named bool 127; the test as a two-arm switch on the mode field 164 (540
// bytes, query still inlined); accessor and bool together 127; the accessor returning short into a short count 129.
// Round 69 (lane 16, fast with 0x21b0e0, which agrees with the plain check here; with 0x14dde0 alone the reduced image
// gives 139 at 543 bytes): `__assume(skip < player_count)` before the query 127 (same code); the random draw, the
// query and the skip loop in one forceinline helper taking the count 127 (same code); skip and player declared at
// the top of the else arm 127 (same code); the audible test on the request's copy 170; one offset vector shared by
// both arms 127 (same code). The query stays inlined in all five.
// Round 290: Shared offset/outer selected-player/outer camera workspace subsets 1-7 all 127;
// complete workspace with native signed count 129. Original declarations and count restored;
// entry frame/copy agree, detail retention and first-player expansion remain.
// Round 289: signed-byte selected player, with native count/skip and shared offset
// workspace subsets: 132/134/148/149/132/134/148/149. Original carriers and complete body
// restored; detail retention and unwanted first-player expansion remain.
// Round 291: Source/offset/velocity overlap-safe CRT copies, subsets 1/2/4/3/5/6/7,
// then all with native flag, 190/180/123/193/185/174/186/186. Four-point best rejected; original copies restored.
// Round 247: Native request-offset output workspace with four complete publication orders and
// early/late success: 110/110/110/110/110/110/110/110. Keep original field order and early success,
// 110 plain at 508/508; detail retention, offset publication and first-player expansion remain.
// Round 251: Complete two-use camera-position value, mutable/const with original/audible-done/no-player-done
// finalization, 168 in all six forms; native short count on the final two graphs 169/169 (reduced control
// 124). Original whole body restored at full score 110; query expansion and detail retention remain.
// Round 253: Final-position offset production with native count, source flag member and byte-result
// subsets 0-7: 161/161/161/161/164/164/164/164. All original storage and source restored;
// frame ownership regresses and the first-player query still expands.
// DL241: Counted actual first/next-query dispatch, long/short/word/dword visits with
// native/temporary audible output: 195/199/199/194/217/222/222/216. All regress; original two-
// stage selection and body restored. Entry frame/copy agree; first-player expansion and detail
// retention remain.
// Round 469: One counted first/next-player traversal, short/word/long/dword visit counter, then enclosing selected-player lifetime: 121/121/129/131/121/121/129/131. Original two-stage selection restored; query expansion remains.
// Round 473: Complete failure-valued bool/byte/short/long completion, with
// request/native-local audible offsets: 144/144/143/142/168/168/168/167.
// All restored; first-player expansion and detail/offset homes remain.
// N322: Original positive byte/char/short/word/long/dword completion carriers:
// 131/131/135/135/134/134; native long/byte admission-produced results 176/159.
// Original common tail, result, native offset and complete body restored; first-player expansion remains.
// Round 368: Uniform direct request/source/tag roots, seven subsets, then all with native count/skip:
// 154/173/155/162/136/169/151/149; original complete body restored.
// DL247: Coordinated ordinary-inline first-player contract with native offset, CRT source
// copy and repeated definition index: 110/134/110/134/141/165/141/165. All provider users
// retain their preview scores; query still expands. Original contracts and body restored.
// DH301: Whole detail-input native/immutable/assignment/memcpy ownership, each with
// original or twice-used definition-index ownership: 167 in all eight forms. All regress;
// original complete input observations and body restored. Detail/offset transport and
// first-player expansion remain; frame 0xc agrees on the original body.
// Round 345: existing bounded-draw/next-player/camera forceinline declarations, seven subsets; all with
// nested generator: 110/110/110/110/110/110/110/110. Original body and contracts restored. Detail/offset
// transport and first-player expansion remain.
// J241: Shared offset generation with native aggregate/vector-setter/CRT publication and
// early/late completion 188/190, 197/199, 188/190; native short-count pair 188/190. Frame
// grows from 0xc to 0x10; first-player query remains expanded and the shared graph has four
// static calls versus six in retail. Original entire body and all offset/camera observation
// points restored; detail/offset transport and query expansion remain.
// DL251: Zero/nonzero first-player initialization, aggregate publication before or after request
// metadata, retail camera order, then existing vector setter: NOT kept even at 10 because the
// redundant guard requires a byte match; original query expansion and offset publication remain:
// 129/26/25/26/11/10/114/114.
// Original complete source restored; no eligible gain.
// B389: Positive branch-assigned completion without an entry default, bool/byte/short/long,
// with original then early audible completion: 152/159/174/176/152/159/174/176. All regress;
// original completion and full body restored; first-player call and detail/offset homes remain.
// Y560: Complete camera const-pointer/reference/const-reference/value at the lookup,
// original audible output then temporary/copy: 124/124/124/137/137/137/137/150. NOT kept:
// no byte match; original camera and complete body restored; first-player expansion remains.
// M343: One admitted-request graph from the reused attached-source outcome, bool/byte/short/long,
// with native audible offset 154/154/156/156, with temporary/copy 182/182/183/183. Original
// complete body restored; query expansion and detail/offset homes remain.
// NOT kept: unmatched admission outcomes; every form regresses.
// J246: Actual mode value reused for admission/publication, char/byte/short/long:
// request output 131/131/132/132; native temporary/copy 158/158/160/160.
// NOT kept: sign extension replaces the native mask, lengths grow to 518/540,
// and the first-player query still expands. Original whole body restored.
// B406: Final output-mode completion, bool/byte/short/long positive 146/146/146/146;
// complementary output-mode completion 145/145/145/145. Original carried AL result
// and entire body restored; native first-player call and offset/detail homes remain.
// B410: Native input-detail/pooled-sound/output-source lexical homes, seven subsets,
// then the complete request/tag/player/camera/completion identities: 110 each.
// Original names and whole body restored; first-player call expansion and native
// detail/offset transport still differ.
// M353: Shared admission/traversal remaining count, long/short with while/for,
// native audible output 110/110/113/113; temporary/copy 130/130/141/141.
// No gain; original separate count/skip, output and complete body restored.
// DH332: Typed source/offset/velocity copies, seven subsets then complete backward ranges:
// 172/181/202/114/165/175/196/182. NOT kept: all regress; query expansion and detail/offset transport remain.
// Original complete body and contracts restored.
// DH336: Declared byte/char/word/long completion with original bool storage,
// request output then native temporary/copy: 110/110/129/128/127/127/153/152.
// Original Boolean contract and complete body restored; first-player expansion remains.
// Y581: Serial attached-completion then fallback dispatch, bool/byte/short/long,
// original request offset 110/131/135/134; native temporary/copy 134/151/188/187.
// NOT kept: tested completion requires equality; first-player query still expands.
// Original whole body restored; native detail/offset transport remains.
// B448: Complete fallback selection/placement/publication provider, detail and source pointer/reference, forced/ordinary inline:
// 159/159/159/159/434/434/434/434. NOT kept: no byte match; complete original body restored.
// M390: Success-owned common request-flags publication, dword/long/word/byte,
// original output then native temporary/copy: 167/167/171/157/196/196/200/191. NOT kept: tested
// completion needs equality; original body restored, query/offset transport remains.
// Round 53 (m3 lane 2, fast with 0x21b0e0): shapes meant to cool the query's call site: the player arm with its own
// finalization and `return true` 190 (535 B); both arms returning 180 (533); an early `return false` with its own
// finalization when no player 180 (524); the audible arm jumping past the else 110; the query in a `for` initializer
// 110; the mode through a named long 110 (same code). The query stays inlined in all six; `return` shapes do not cool it.
// B448: Complete fallback selection/placement/publication provider, detail and source pointer/reference, forced/ordinary inline:
// 159/159/159/159/434/434/434/434. NOT kept: no byte match; complete original body restored.
// AC559: Whole signed player-count admission/rejection, bool/byte/short/long:
// eight at 110, 508/508. NOT kept: no equality or query-call recovery; original
// result, live count, request transport, queries and complete body restored.
// MiniMax C (11-05): no new form, no lower score: the first-player query is still expanded here, and
// the audible arm still stores the offset in the request instead of retail's temporary and copy.
// Round 152 (m3 lane 6, fast with 0x21b0e0): `while (skip--)` 110; the offset declared at the top of the player block 110;
// `result = true` before the player flags 110, at the end of the audible arm 110 (same code each); the player count read
// before the audible test (plain else) 127. Diagnostic: a plain out-of-line next-player helper in this /Ob1 file stays a call
// and the query stays inlined (143, 473 bytes). Lead: retail inlines 0x14de10 here through LTCG, ours through the header twin;
// if LTCG spends its inline budget on the hotter skip-loop site first, the query would stay out of line. Testing it needs
// 0x14de10 inlinable by LTCG (its file, src/unknown_14b560.cpp, was held by another lane this round).
// Round 154 (m3 lane 5; plain unless marked fast): that lead tested: the skip step through the real 0x14de10 with its noinline
// dropped 110 (same code; LTCG inlines the step but still inlines the query, and 0x219ed0 0 -> 110 inlines 0x14de10 as well);
// with the draw through the existing 0x20b100 too 110 (same code); 0x14dde0 as `return function_14de10(NONE);` (no noinline)
// 110 (0x219ed0 110, 0x13c250 2); the player arm as a separate `if (!result)` block 110 fast; the mode as an if/else 110 fast
// (same code each). Diagnostic, not keepable: `#pragma optimize("s", on)` 254 at 405 bytes (frame pointer, and the query, the
// step and the camera lookup all called), so retail is speed code; but retail does not align the skip loop where ours pads it
// with `lea esp, [esp]`, which also says retail's player block has a lower static frequency. Every retail site that inlines
// 0x14dde0 (0x11b350, 0x13c250, 0x15c150, 0x225730) has the call at conditional depth 0-1; every one that calls it (0x125b40
// 4, 0x1df3e0 3, 0x219ed0 3) at 3 or more; ours is at 2 (else, count test).
// P384: Complete detached-source admission in bool/byte/char/signed-char/short/word/int/long:
// 110/110/110/110/110/110/110/110. NOT kept: no equality or first-player call recovery.
// Original source observation, direct attached test, both complete request arms and body restored; detail/offset transport remains.
// Round 222 (m3 lane 3, fast with 0x21b0e0): a 32-form screen of five forms alone and together: the skip loop as
// `for (; skip > 0; --skip)` 110 (same code); the query before the draw 112; the audible offset through a temporary copied
// after the 0x21bfb0 call 134; `result = true` first in each arm 151; a short count 110 (same code); best combination 110.
// The query stays inlined in every form.
// Round 61 (m3 lane 2, fast with 0x21b0e0; baseline 110): `do { } while (false)` around the player block 251 (589 B), around
// the whole else arm 251 (589 B); the skip loop as `while (--skip >= 0)` 112; the player declared ahead of the draw and
// assigned after it 110 (same code); the count test as an empty `<= 0` arm with the block in its else 110 (same code); the
// skip loop as a guarded do-while with a pre-decrement test 114 (510 B). The query stays inlined in all six. The audible
// field is a 4-bit value and retail's else arm starts at the count read, so no test on it is hidden there.
// Round 98 (m3 lane 16, fast with 0x21b0e0; aligned count in brackets, control 110 [25]): one offset vector at function
// scope, filled by 0x21ce60, passed to 0x21bfb0 and assigned to the request's offset: the assignment first 134 [34]
// (534 bytes), after the callbacks with the result first 127 [26], after the size 135 [34], result last with the
// assignment after the callbacks 132 [34] or first 134 [34]; the assignment through the existing vector3f_assign after
// the callbacks, first or after the size 151/149/151 (550 bytes, float moves); the arms swapped under `!= 1` 119
// [40] (510 bytes), with the offset vector 151 [48]; the query stays inlined in all ten. Diagnostic (a repeated
// count test, always true, reverted): the query becomes retail's call and the audible arm is then retail's exactly
// with the order flags, index, callbacks, offset assignment, size, `result = true` (15 [7], 509 bytes; memcpy for the
// assignment is the same code; the assignment first, second or third 19/18/17, after the size 31, with the result
// first 24/23/22/20/35); the 7 left are the player arm's flag byte in DL for CL and the listener base loaded before
// the index is scaled. Without the query's call that form reads 132, so nothing is kept.
// Round 108 (m3 lane 9, fast with 0x21b0e0, control 110): the definition read in place (no `definition` local) 154; the
// player arm's `source->audible = 1;` before the draw 112; the camera read at each use 122; `request->type = 0x10;` before the
// mode 114; the player arm's `request->flags = 7; result = true;` before the camera lookup 139; `definition[4] == 0 ? 2 : 0`
// 110 (same code). The query stays inlined in all six.
// M3 lane 10 r89 (fast with 0x21b0e0, 0x14dde0, 0x219ed0): the definition moved after its caller 0x21b0e0 (with a
// declaration) 110; `--skip` before the step in the skip loop 110; `0 < player_count` 110; a const sound pointer 110;
// `inline` on this definition 110 (0x21b0e0 still calls it). The query stays inlined in all five. Sites seen: 0x11b350
// (depth 0) and 0x13c250 (depth 1) inline it, 0x1df3e0 (`a && b && !c`) and 0x219ed0 (`a && b`, then the audible test)
// call it; retail's else arm has only the count test above the call (no hidden test in its code), so what differs
// is the call site's static frequency as LTCG estimates it.
// MiniMax D (11-10): no new form, no lower score: the first-player query is still expanded here where retail
// calls it, and every way to make the call is outside this file or a forbidden form.
// R149 (m3 lane 7, fast with 0x21b0e0): new helper shapes for the random-player pick, all leaving the query inlined or
// the helper out of line: count test, draw, query and skip loop in a helper returning whether a player was picked (the
// caller's test then threads away) as `inline` or `static` 268 (390 B: the helper stays a call), as `__forceinline` 110
// (same code); the same helper returning the player or NONE, the caller testing `!= NONE`: forced 159 (518 B, the NONE
// test is emitted, query still inlined), `inline` 276 (382 B); draw, query and skip loop in a helper taking the count
// (the count test stays in the caller): `inline` or `static` 219 (397 B), forced 110 (same code).
// R151 (m3 lane 7, fast with 0x21b0e0, 0x14dde0, 0x14de10 and the query's ten matched callers): callee-side spellings of
// 0x14dde0 to change its inline cost: the scan without the globals local 110, as a while loop 110, through a const
// globals pointer 110, with `i` declared before the loop 110 (each the same bytes there, the query still inlined here);
// an early `return i` in the loop 108 but
// 0x14dde0 then differs (34 bytes) and 0x219ed0, 0x13c250, 0x15c150, 0x225730 lose; the scan tested on `result == NONE`
// 129 with the same losses (37 bytes). The site-frequency lever left is the ruled-out always-true test above the call.
// Round 113 (m3 lane 9, fast with 0x21b0e0, 0x14dde0 and 0x219ed0; 0x14dde0's file is held by another lane this
// round, so only caller forms): the offset generator called before the random draw 141 (514 B), between the query and
// the skip loop 146 (537 B); in the player arm, `source->audible = 1` after the offset call 113, last 110; the velocity
// before the compressed forward 103 (masked 30 -> 36, away from retail's forward-first order); the location call after
// the forward and velocity 112, before the position add 113; velocity before the location call 112; flags and result
// before the forward and velocity 130 (511 B); the forward before the position add 111. The query stays inlined in all ten.
// Round 173 (m3 lane 6, plain with 0x219ed0/0x14dde0, both stay MATCH): the skip step through the real 0x14de10 instead of
// the inline copy (diagnostic) 143 at 473 bytes, the query still inlined; the count tested `!= 0` 110 (same code); the skip
// loop as `while (skip != 0)` 110 (same code); the count read at each use with no local 110 (same code); the skip loop as a
// counted for 110 (same code); the count test as `>= 1` 110 (same code); the skip loop as `while (skip >= 1)` 110 (same
// code); skip and player declared at the top of the else arm 110 (same code). The query stays inlined in every one; the
// known match needs the ruled-out implied test.
// M3 lane 3 r238 (fast with 0x21b0e0, 0x14dde0, 0x219ed0): the flag7 store before the requested-audible copy at the end
// 110 (other code, aligned 33 -> 35); the query stays inlined. I found no other caller-side form these notes do not list.
// P459: Raw source-mode char/short/long/byte payloads at the original attached guard, original/native temporary output:
// 110/110/110/110/127/127/127/127. NOT kept: native first-player call and detail/offset transport not recovered; original complete body restored.
// M3 lane 7 r161: no unlisted form found (each candidate, from the query's position to the skip-loop and temp-offset
// shapes, is listed above); the first-player query's call boundary is still the whole difference.
// M3 lane 6 r182 (fast with the query's callers and its four inlining sites, control = full 110): 0x14dde0's scan
// through a walking element pointer 110 (the query still inlined; 0x14dde0 3 and its four inlining sites 2-4); 0x14dde0
// as a `while (i < 4 && ... == NONE) i++` search with a ternary return 129 (486 B; 0x14dde0 20, 0x13c250 268); the
// audible arm's `source->audible = sound->source.audible` 110 (same code); the player arm's four spatial stores
// through one `s_sound_position *spatial` 110 (same code); a true `__assume(sound->source.audible != 1)` at the top
// of the player block 110 (same code: an assumption is no conditional level for the call site). The query stays inlined.
// MiniMax S (11-14): no new form, no lower score (110): the acquisition schedule and the first-player query (expanded
// here, called in retail) are unchanged; the earlier rounds' result, workspace, copy and payload forms land at 110 or
// worse, and the call boundary of that query is the whole difference.
// P525: Actual request flags/mode/type full-width signed field storage, seven
// graphs then complete int units: eight 110 at 508/508 bytes. NOT kept: no native
// offset transport or first-player call recovery; original request record and complete body restored.
// Round 248 (m3 lane 3, fast with 0x21b0e0, control 110): the query stays inlined in all five. `if (!result)` in place of
// `else` 110 (same code: the flag test is folded before the inliner weighs the site, unlike round 166's memory re-test);
// the arms as two tests of a named `bool audible` 138 (518 bytes); the player-picking arm first with its own return and the
// tail written in both arms 159 (537 bytes); retail's audible arm (offset in a temporary copied into the request after the
// 0x21bfb0 call, result set last) 134 (534 bytes); that with `player` declared at function scope 134. The query's ten other
// call sites are all matched (six call it, four inline it), so its own body cannot move.
// P562: Actual count/remainder/selected-player declarations at function entry,
// six orders and two full lexical graphs: 110/110/110/110/110/110/110/110. NOT kept:
// every form ties; original declarations, producers and whole body restored.
// Frame 0xc agrees; native detail transport and first-player call remain.
// @retail 0x21cc60
bool looping_sound_prepare_detail(s_type_a82d9f const *detail, long looping_sound_index, s_looping_detail_request *request)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	byte const *definition = g_4e3b44[detail->sound_definition_index & 0xffff].bytes;
	s_type_99c531 *source = &request->source;
	*source = sound->source;
	source->unknown02 = 0;
	request->mode = definition[4] ? 0 : 2;
	request->type = 0x10;
	if (sound->source.audible == 1)
	{
		source->audible = 1;
		vector3f offset;
		function_21ce60(detail, &offset);
		function_21bfb0(looping_sound_index, detail->sound_definition_index, (s_sound_marker const *)&offset, source);
		request->flags = 0x2f;
		request->looping_sound_index = looping_sound_index;
		request->callbacks = &g_44a130;
		request->offset = offset;
		request->tracking_data_size = sizeof(request->offset);
		result = true;
	}
	else if (sound->source.audible != 1)
	{
		long player_count = *(short *)&g_4e8c20->unknown00[8];
		if (player_count > 0)
		{
			long skip = random_index(&g_4e7408->seed, (short)player_count);
			long player = players_first_active_local_player();
			while (skip > 0)
			{
				player = local_player_next_inline(player);
				--skip;
			}
			s_local_camera *camera = local_camera_get(player);
			source->audible = 1;
			vector3f offset;
			function_21ce60(detail, &offset);
			vector3f_add(&offset, (vector3f const *)&camera->position, (vector3f *)&source->spatial.position);
			function_11bed0(&source->spatial.location, &camera->position);
			source->spatial.compressed_forward = vector3d_compress(g_4687a8);
			source->spatial.velocity = *g_4687a4;
			request->flags = 7;
			result = true;
		}
	}
	source->requested_audible = source->audible;
	((s_looping_source_flags *)source)->flag7 = true;
	return result;
}

bool g_4e636d;
real sound_get_minimum_distance(s_sound const *sound, long definition_index);

/* reads the distances of the definition's first track that has a loop sound
   (the maximum is read and dropped) and then scans the detail sounds; retail
   tests the first track on every pass and keeps both distance reads out of line */
// @retail 0x21d060
void function_21d060(long definition_index, s_type_99c531 const *source)
{
	if (g_4e636d && source->audible == 1)
	{
		looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
		short i = 0;
		while (i < definition->track_count)
		{
			looping_sound_track_definition *track = definition->tracks; /* never advanced */
			if (track->loop_sound_index != NONE)
			{
				real minimum = sound_get_minimum_distance((s_sound const *)source, track->loop_sound_index);
				sound_get_maximum_distance((s_sound const *)source, track->loop_sound_index);
				if (minimum != 0.f)
					return;
				break;
			}
			++i;
		}
		for (long i = 0; i < definition->detail_sound_count; ++i)
		{
			if (definition->detail_sounds[i].sound_definition_index != NONE)
				break;
		}
	}
}

struct s_looping_voice_group
{
	short count;
	short voice_indices[16];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

struct s_looping_voice_counts
{
	s_looping_voice_group definition;
	s_looping_voice_group source;
};

struct s_sound_playback;
struct s_sound_voice;
extern s_sound_voice *g_4e6378;

struct s_looping_voice_view
{
	long sound_index;
	byte unknown04[8];
	short channel_index;
	byte unknown0e[0x24 - 0xe];
};

void function_126960(s_sound_playback *sound);
__declspec(noinline) void __stdcall function_127320(long datum, long count);
void function_128500(long sound_index, s_looping_voice_counts *counts);
short function_128a60(long sound_index, short count, short const *voice_indices);

/* retail expands the permutation getter in function_21c190 and calls it elsewhere; these inline
   redeclarations give the compiler that freedom. clang rejects an inline declaration after a
   non-inline definition, so the port build leaves them out. */
#ifndef __clang__
inline dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_type_5ef569 *sound, looping_sound_definition *definition, long track_index, short arg_58ecd0, bool clear);
inline void looping_sound_set_permutations(s_type_5ef569 *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short arg_58ecd0, dword permutations, short permutation);
inline long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long arg_58ecd0);
#endif

// MiniMax C (11-10): no new form, no lower score (35); a permuter run over the body (35 tries) stayed at 35, `int previous` for retail's movsx measures 101 (618 bytes) and the set path's store written through a pointer local 35 (0x21cbe0 still matched); all restored.
// score 35 (was 35): the get path is retail's since 0x21cb90's shared-state test is two bit tests; left:
// the set path reads the track index inside its arm (`add eax, 7`) where retail reads it before the
// flag test (`lea [x + x*4 + 0x23]`), retail extends the previous permutation (`movsx eax, ax`), retail
// spills the definition before the result byte, and the 0x2194c0 arm's `push ebx`/`lea edx` order
// (BLOCKED-BY 0x2194c0's parameter order). Earlier: both permutation paths read the track index inside
// their arms and retail loads the flags into EAX for the take test.
// Round 36: the take twin indexing the track entry twice 146 (confirmed); the previous value through
// the existing 0x21cc30 with an `inline` declaration 129 (retail's `movsx`, confirmed); the helper
// without `inline` 172 (called out of line); `long previous` 129 (the same `movsx`). All restored.
// Round 106: the transition flag set through the existing word_flags_set 75 (kept: the flag store
// through a pointer stops the track-index read being reused across the pitch-range call, so the
// definition takes ESI); the playing record before the definition 50 (kept); on that, `result`
// declared before the pitch-range call 48 (two points, not kept); the previous value through the
// existing 0x21cc30 with an `inline` declaration 127 (retail's `movsx`, one instruction more);
// the set through the existing 0x21cbe0 with an `inline` declaration (same code as written);
// 0x21cb90 indexing the track entry twice 146 (its own 10 unchanged; the take path then reads
// the index before the test with retail's `lea`); with `result` late and 0x21cc30 65; `long
// previous` 65 (same code).
// Earlier: result first 176; tag per use 236; tag/range/mask names 176; outputs declared first 176;
// counts at entry 176; reasons before span selection 176; native selected voice group 188; short
// previous 166. Round 180: existing get/previous/set helper calls, seven subsets 215/199/245/224/282/
// 269/315 (called out of line); short previous in if/else arms 166. Round 189: direct offset/track/both
// 166/166/166; update receiver at each use 187; char/short/long result 172/159/160; short result with
// offset/track/both 159; separate success return 137 (frame 0x5c, no result byte); on it long
// previous/range/permutation/all 166/152/177/165; direct false default 137. Round 191: admission
// result in bool/byte/short/long 146/147/160/156, with tag/mask/range names the same.
// Round 82: one `result` set by the stop path 166 (retail frame and both tails); existing set-chunk
// call (same code); the take twin written single-exit 97; reason before indices 93; the existing get
// helper with an `inline` declaration in place of the twin 93 (same code, the big callers unchanged);
// existing set-permutations call 224 (out of line); existing previous call 192 (out of line), with an
// `inline` declaration 163 (inlined, adds retail's `movsx eax, ax`, which shifts the listing; all
// three helpers so 161); `long previous` 163 (the same `movsx`); take twin `__forceinline` 166; flag
// store through a second record lookup 156 (88 on 97); the set-path index read into a local before
// the flag test 163 (still read inside the arm); the record before the definition 94; the track
// definition before the state offset 93.
// Round 307: Complete stable track/policy/range input subsets 109/174/179/194/195/188/199;
// all with widened previous result 201. Original field observations and native scalars restored;
// track-index retention, definition/mask/range homes and flag/index schedule remain.
// Lane 13 round 24 (previous note 50, was 93): 0x21cb90 indexing the entry twice with a long previous 67; the
// pitch-range result as long 79; previous preset to NONE and set under the flag test (long) 136; 0x21cb90 with the
// fallback arm first 50 (same code); 0x21cb90's track index as char 50 (0x21cb90 24, 0x21b940 23, 0x21c400 378).
// Lane 5 round 113 (fast, agrees with plain): the set path through the existing 0x21cbe0 with an `inline` declaration
// in place of its body written by hand 50 (same code, kept); 0x21cb90's track index short 50 (0x21cb90 24, 0x21c400
// 370); a flags local with the twice-indexed take 146; 0x21cc30 with an `inline` declaration on this body 129 (619
// bytes, retail's `movsx eax, ax`), with the twice-indexed take 67 (aligned 25 of 180 against 26: round 106's and lane
// 13's forms, confirmed); the twice-indexed take alone 146 (confirmed). Diagnostic: 0x2194c0's parameters swapped
// everywhere 49 (0x21cb90 matches); the 0x2194c0 arm's argument schedule here mirrors the 0x219370 site's, not that
// cause.
// Round 442: native byte selected range/full count/full voice-result domains, seven subsets
// 92/110/125/61/101/109/126; complete graph with result initialized before pitch selection 125.
// Original scalar domains, shared helpers and body restored; early index/flag scheduling remains.
// Round 142 (fast; aligned count in brackets, control 50 [43]): `bool result = false` after or just before the flag store 48 [41]
// (retail's `mov [esp+0x1c], esi` first; under the keep bar, restored); 0x21cb90 with a flags local 50, with that and the twice-indexed
// take 146 [43]; the twice-indexed take with 0x21cc30 inline 67 [40]. Diagnostics, the take written out here (not keepable): 53 [20],
// with an entry pointer and flags local 138 [22], with 0x21cc30 inline 122 [19] and 150 [21], the set path written out as well 53 [20],
// 138 [22] and 150 [21], with the result moved 51 [18]. Diagnostics, 0x2194c0's parameters swapped everywhere (0x21cb90 0): 49 [30], with
// the result moved 47 [28], with the twice-indexed take 144 [28], with 0x21cc30 inline 65 [25]. BLOCKED-BY 0x2194c0 for that arm's registers.
// F361: Entry-declared result, false initialization after playing/tag/offset/track/
// handle/playback/pitch/take producers: 50/48/48/48/48/48/50/56, all at 616 bytes.
// NOT kept: two-point gain below threshold; original initializer and complete body restored.
// Round 110: two-use long/short track-index locals 142/162 (619/628 bytes); force-inline get/set
// declarations 50 each (same code); long or nested previous 129 each; force-inline previous helper 129;
// implicit previous conversions 50 (same code). NOT kept: every gain-free form; original body restored.
// MiniMax C (11-05): no new form, no lower score: the take path still tests the flags in memory where retail
// loads them into EAX, and the previous value still comes back without retail's movsx.
// Lane 13 round 66 (fast, plain for the kept form; aligned count in brackets, control 50 [43]): 0x21cb90's test as
// `(flags & 0x10) || (flags & 0x20)` 35 [11] (kept: retail's flags load into EAX, track index read before the test
// and `lea`; 0x21cb90 still merges it into one memory test, 10); with the twice-indexed take 35 (same code); the
// twice-indexed take alone 146 [43]; on 35: the previous value through 0x21cc30 with an `inline` declaration 101
// [9] (618 bytes), with `bool result = false` after the flag store 99 [7]; that result move alone 33 [9] (two points,
// restored). Diagnostics (contributor bodies, not kept): 0x21cbe0's test spelled the same way 114 [8] (retail's set
// path exactly, 0x21cbe0 still a match); with it, the inline 0x21cc30 previous (as a direct argument) and the moved
// result 2 (only the 0x2194c0 arm left); 0x2194c0's parameters as (ref, value) everywhere on top: a byte match here
// and in 0x21cb90. A named set pointer in 0x21cb90's fallback arm 2 (same code).
// Round 222 (m3 lane 3, fast, re-measured on 35): `bool result = false` right after or just before the flag store 33/33
// (two points, restored); `long previous` 101 (618 bytes: retail's movsx, the inlined set path still 2 bytes long), with the
// moved result 99/99; the result declared just before the channel test or after the set-chunk call 177/177 (574 bytes).
// Round 98 (m3 lane 16, plain; APPLIED 11-10 by the m3 coordinator, full check 0 lost, owners still matched), build/r98/held-21c190.patch: lane 13 round 66's recipe
// measured whole in a plain check: 0x21cbe0's test as `(flags & 0x10) || (flags & 0x20)`, 0x2194c0's parameters as
// (ref, value) at its definition and both calls (0x21cb90, 0x219070), the previous value through the existing 0x21cc30
// with an `inline` declaration as the direct argument, and `bool result = false` after the flag store: a byte match
// here and in 0x21cb90 (35 -> 0, 10 -> 0); 0x21cbe0, 0x21cc30, 0x2194c0, 0x219110, 0x21b940 and the other matched
// functions of the two contributor files stay matched, and 0x219070, 0x2192b0 and 0x219310 stay at 3. 0x21cbe0 and
// 0x2194c0 are contributor bodies, so the code is back as it was. Subsets of it (fast, which gives the whole recipe as a
// match too): without 0x21cbe0's two bit tests 97 (618 bytes); without the result move 2; without the inline
// 0x21cc30 previous 110; 0x2194c0's parameter swap alone 33 (0x21cb90 a match in all four).
// @retail 0x21c190
bool function_21c190(s_type_5ef569 *sound, s_type_06b94f *track, long sound_index, dword *seed)
{
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	long offset = g_44a188[track->next_state];
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	long definition_index = *(long *)((byte *)track_definition + offset + 4);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
	word_flags_set(&playing->flags, 3, true);
	bool result = false;
	short arg_58ecd0 = function_218f50(playback, playing->pitch_range_index, playing->pitch);

	/* Retail expands the permutation helpers here, but calls them from
	   function_21b940. Keep the same shared/local mask rules. */
	dword permutations = looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, arg_58ecd0, true);

	short permutation = function_219110((s_set_ref *)playback, arg_58ecd0, &permutations,
		(short)looping_sound_get_previous_permutation(definition, playback, playing->pitch_range_index), seed, NULL, false);
	looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, arg_58ecd0, permutations, permutation);

	sound_playback_set_chunk(sound_index, definition_index, arg_58ecd0, permutation, 0);
	if (playing->channel_index != NONE)
	{
		s_looping_voice_counts counts;
		function_128500(sound_index, &counts);
		short count;
		short const *indices;
		long reason;
		if (counts.source.count >= counts.source.limit)
		{
			count = counts.source.count;
			reason = 5;
			indices = counts.source.voice_indices;
		}
		else if (counts.definition.count >= counts.definition.limit)
		{
			count = counts.definition.count;
			reason = 6;
			indices = counts.definition.voice_indices;
		}
		else
			count = 0;
		if (count > 0)
		{
			short voice_index = function_128a60(sound_index, count, indices);
			long stopped_sound = voice_index == NONE ? sound_index : ((s_looping_voice_view *)g_4e6378)[voice_index].sound_index;
			if (stopped_sound != NONE)
			{
				function_127320(stopped_sound, reason);
				result = stopped_sound == sound_index;
			}
		}
	}
	track->field_c_4 = track->next_state;
	return result;
}

long function_125f70(long definition_index, s_looping_detail_request *request, long *reason);
// Matches (m3 lane 14 r154, from lane 14 r139's lead) with: the sounds cleared by memset and the mask cleared ahead
// of the gains; a count local in each pitch-range loop; the pitch through a bounds pointer and `lower`, with the
// range-times-gain and playing pitch grouped ahead of `lower` (retail adds the playing pitch first; without the
// grouping pair the full build adds `lower` first, 2); the first loop's range pair read through a pointer at its
// minimum (bounds->minimum / maximum: 4); the active bit tested at each use; the range sound's index named, with the
// entry looked up from the name and the level stored through a second lookup of sounds[i] (retail's two index
// products; through `entry`: 236 at 1907 B); the range's level copied into a long ahead of the sum (retail's stack
// copy; gains[i] read directly: 119); the links' last byte typed char and set to NONE; the detail request's view at
// 0xa0 bytes; the track definition declared ahead of the track; and the ring step stored and then tested. The
// reduced image shows the full build's pitch order only with 0x127e20 on its address list.
// @retail 0x21b0e0
void function_21b0e0(bool update)
{
	long index = next_sound_datum(LOOPING_SOUNDS, NONE);
	while (index != NONE)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
		if (update && sound->update_phase != *((byte *)g_4e6380 + 0x7f) &&
			(!(sound->flags & 2) || sound->playing_sound_count == 0))
		{
			function_21b070(index);
		}
		else
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
			for (long track_index = 0; track_index < definition->track_count; ++track_index)
			{
				looping_sound_track_definition *track_definition = &definition->tracks[track_index];
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
				track->completed_count = 0;
				if (sound->state == 2)
					continue;
				if (track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;
					s_looping_sound_class *sound_class = &((s_looping_sound_tables *)g_51ebd4)->classes[playback->sound_class];
					if (!(fabs(sound_class->gain_change_rate) < 0.0001f))
					{
						real step = ((s_looping_sound_system *)g_4e6380)->elapsed_time * sound_class->gain_change_rate;
						approach_126660(&track->gain, sound->source.scale - track->gain, step);
					}
					else
						track->gain = sound->source.scale;
				}
				if (update && track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
					long definition_index = playing->definition_index;
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
					s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_51ebd4)->pitch_modifiers[playback->playback_index].pitch_bounds;
					real lower = (real)pitch_bounds->lower;
					real pitch = (((real)pitch_bounds->upper - lower) * track->gain + playing->pitch) + lower;
					c_class_219e90 *controller = controller_get(sound->controller_index);
					if (controller->definition_index == NONE)
						random_next(&controller->field_8_4);
					dword seed = controller->field_8_4;
					short previous_pitch_range = playing->pitch_range_index;
					short selected = function_218f50(playback, previous_pitch_range, pitch);
					if (playback->flags & 0x2000)
					{
						long sounds[9];
						dword active_mask = 0;
						memset(sounds, NONE, sizeof(sounds));
						long gains[9] = { 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000 };
						s_track_sound_iterator iterator;
						long current;
						track_sound_iterator_new(&iterator, track->sound_index);
						while ((current = track_sound_iterator_next(&iterator)) != NONE)
						{
							s_looping_track_sound *entry = track_sound_get(g_4e637c, current);
							if (entry->definition_index == definition_index && entry->state == 2)
								sounds[entry->pitch_range_index] = current;
						}
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							s_permutation_set *set = &g_51ebd4->sets[playback->pitch_range_base + i];
							short const *range = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short *)((byte *)set + 2)].minimum;
							gains[i] = looping_sound_pitch_attenuation(playback, set, pitch);
							real clamped = pitch < (real)range[0] ? (real)range[0] :
								pitch > (real)range[1] ? (real)range[1] : pitch;
							if (clamped == pitch)
								active_mask |= 1 << i;
						}
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							if (!(active_mask & (1 << i)) && sounds[i] != NONE)
							{
								function_127320(sounds[i], 8);
								sounds[i] = NONE;
							}
							if ((active_mask & (1 << i)) && sounds[i] == NONE)
							{
								long created = function_21b940(index, definition_index, i, (short)track_index, 2, &seed);
								if (created != NONE)
								{
									if (selected == i)
										track->sound_index = created;
									track_sound_get(g_4e637c, created)->track_value = 0xc2800000;
									sounds[i] = created;
								}
							}
							long sound_index = sounds[i];
							if (sound_index != NONE)
							{
								s_looping_track_sound *entry = track_sound_get(g_4e637c, sound_index);
								long gain_bits = gains[i];
								real gain = *(real *)&track_definition->value08 + *(real *)&gain_bits;
								track_sound_get(g_4e637c, sounds[i])->track_value = *(dword *)&gain;
								entry->loop.unknown07 = NONE;
							}
						}
					}
					else if (selected != previous_pitch_range)
					{
						long replacement = looping_sound_find_sound(playing->looping_sound_index, playing->definition_index, selected, (short)track_index);
						if (replacement == NONE)
							replacement = function_21b940(playing->looping_sound_index, playing->definition_index, selected, (short)track_index, 2, &seed);
						if (replacement != NONE)
						{
							track_sound_get(g_4e637c, replacement)->pitch = playing->pitch;
							function_126df0(1, replacement, track->sound_index, 0.75f);
							track->sound_index = replacement;
						}
					}
				}
			}
			if (sound->state != 2 && !(sound->flags & 4))
			{
				for (long i = 0; i < definition->detail_sound_count; ++i)
				{
					s_type_a82d9f *detail = &definition->detail_sounds[i];
					if (detail->sound_definition_index != NONE && sound->detail_sound_times[i] < ((s_looping_sound_system *)g_4e6380)->time &&
						(!(detail->flags & 1) || !(sound->flags & 1)) && (!(detail->flags & 2) || (sound->flags & 1)))
					{
						s_looping_detail_request request;
						*(word *)&request.source = 0;
						if (looping_sound_prepare_detail(detail, index, &request))
						{
							long reason;
							if (function_125f70(detail->sound_definition_index, &request, &reason) != NONE || reason == 1)
							{
								real delay = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
								sound->detail_sound_times[i] = (long)((double)(delay * 1000.f) + ((s_looping_sound_system *)g_4e6380)->time);
							}
						}
					}
				}
			}
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(LOOPING_SOUNDS, data_next_absolute_index_inlined(LOOPING_SOUNDS, start));
	}
}

/* Channel properties consist of a 0x30-byte base and 0x448 bytes of
   effect/impulse state. Retail clears those two parts separately. */
struct s_looping_effect_playback
{
	byte data[0x420];
};

struct s_looping_impulse_parameters
{
	short type;
	short index;
	real lower;
	real upper;
	long identifier;
};

struct s_looping_channel_effects
{
	dword flags;
	short effect;
	byte unknown06[0x18 - 6];
	s_looping_effect_playback playback;
	s_looping_impulse_parameters impulse;
};

struct s_looping_channel_properties
{
	struct
	{
		dword flags;
		long format;
		real pitch;
		long gain_bits;
		byte unknown10[0x2c - 0x10];
		long controller_index;
	};
	s_looping_channel_effects effects;
};

struct s_looping_channel_spatialization
{
	byte unknown00[0x14];
	real doppler_scale;
	byte unknown18[0x38 - 0x18];
};

struct s_effect_inputs
{
	real values[4];
	vector3f direction;
};
struct s_sound_playback_effects;
void function_222770(long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);
void function_222930(long tag_index, long handle, s_looping_impulse_parameters *parameters);

struct s_channel_class_flags
{
	byte unknown00[0xa];
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word unknown_bits : 5;
	word bit9 : 1;
	word remaining : 6;
	byte unknown0c[0x40];
	char mode;
};

static inline void flag_set_12a1b0(dword *flags, dword mask, bool value)
{
	if (value) *flags |= mask;
	else *flags &= ~mask;
}

// @retail 0x12a1b0
void function_12a1b0(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties)
{
	long definition_index = sound->definition_index;
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_4e6378)[voice_index];
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_channel_class_flags *sound_class = (s_channel_class_flags *)sound_class_definition_get(definition->promotion_index);
	byte *output = (byte *)properties;
	byte const *spatial = (byte const *)spatialization;
	properties->format = (char)definition->unknown03;
	*(short *)(output + 0x10) = definition->promotion_index;
	*(short *)(output + 0x12) = sound->unknowna4;
	*(short *)(output + 0x24) = *(short *)((byte *)voice + 0xe);
	*(long *)(output + 0x14) = *(long *)((byte *)sound_class_definition_get(definition->promotion_index) + 0x10);
	*(long *)(output + 0x18) = *(long const *)(spatial + 8);
	*(long *)(output + 0x28) = *(long const *)(spatial + 4);
	*(long *)(output + 0x1c) = *(long const *)(spatial + 0xc);
	*(long *)(output + 0x20) = *(long const *)(spatial + 0x10);
	bool flag = (bool)(((byte)sound->sound_class >> 3) & 1);
	if (TEST_FIELD_BIT(sound_class->bit3)) properties->effects.flags |= 2;
	else properties->effects.flags &= ~2;
	if (TEST_FIELD_BIT(sound_class->bit1)) properties->effects.flags |= 8;
	else properties->effects.flags &= ~8;
	if (sound_class->mode == 1) properties->effects.flags |= 0x10;
	else properties->effects.flags &= ~0x10;
	flag_set_12a1b0(&properties->effects.flags, 4, TEST_FIELD_BIT(sound_class->bit1) || flag);
	if (TEST_FIELD_BIT(sound_class->bit9)) properties->effects.flags |= 0x40;
	else properties->effects.flags &= ~0x40;
	if (*spatial & 0x10)
	{
		properties->effects.flags |= 0x20;
		memcpy(output + 0x38, spatial + 0x28, 0x10);
	}
	if (*(short *)(output + 0x12) != NONE)
		properties->effects.flags |= 1;
	s_effect_inputs inputs;
	inputs.values[0] = 0.0f;
	inputs.values[1] = (real)((((s_looping_sound_system *)g_4e6380)->time - sound->time) / 1000);
	inputs.values[2] = *(real *)((byte *)sound + 0x1c);
	inputs.values[3] = *(real const *)(spatial + 0x18);
	inputs.direction = *(vector3f const *)(spatial + 0x1c);
	function_222770(definition_index, *(long *)sound->unknown08, &inputs, (s_sound_playback_effects *)&properties->effects.playback);
	function_222930(definition_index, *(long *)sound->unknown08, &properties->effects.impulse);
	*(dword *)(output + 0x48) = sound->field_8_4;
	real scale;
	if (*((byte *)sound + 0x19) & 1)
		scale = (real)(sqrt(1.0f - *(real const *)(spatial + 0x18)) * *(real *)((byte *)sound + 0x1c));
	else
		scale = *(real *)((byte *)sound + 0x1c);
	*(real *)(output + 0x4c) = scale;
}

struct s_looping_driver_channel
{
	byte unknown00[0xd];
	signed char state : 3;
	byte unknown0d : 5;
	byte unknown0e[0x34 - 0xe];
};

struct s_looping_permutation
{
	byte unknown00[4];
	char gain;
	byte unknown05[7];
	short first_chunk;
	short chunk_count;
};

struct s_looping_chunk
{
	byte unknown00[4];
	dword unknown04 : 31;
	dword transition_boundary : 1;
	byte unknown08[4];
};

struct s_looping_chunk_tables
{
	byte unknown00[0x44];
	s_looping_chunk *chunks;
};

/* the pitch range and the permutation a playing track sound is on */
static __forceinline s_permutation_set *track_sound_pitch_range(s_looping_track_sound const *playing)
{
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;

	return &g_51ebd4->sets[playback->pitch_range_base + playing->pitch_range_index];
}

static __forceinline s_looping_permutation *track_sound_permutation(s_looping_track_sound const *playing)
{
	return &((s_looping_permutation *)g_51ebd4->chances)[track_sound_pitch_range(playing)->first_index + playing->permutation_index];
}

struct s_unknown_5c;
struct s_sound_permutation;
struct s_permutation_group;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_51ebe4;

s_unknown_5c *function_221810(short index);
long function_219290(s_permutation_group *group, short index);
void function_12a420(short voice_index);
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index);
void function_12a1b0(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties);
void function_21f8a0(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects);
void __stdcall function_21f720(s_looping_impulse_parameters const *parameters);
void function_21fa80(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects, bool force);
/* The entry locals are read before the two-part clear of the properties (retail copies the
   source scale and the track value into the frame first). The permutation a sound is on is looked
   up at each use in the chunk logic, and the stop arm is reached by clearing the permutation index. */
// @retail 0x21c400
void function_21c400(short voice_index, real gain, s_looping_channel_spatialization const *spatialization)
{
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_4e6378)[voice_index];
	long sound_index = voice->sound_index;
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;
	s_permutation_set *arg_58ecd0 = track_sound_pitch_range(playing);
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (playing->looping_sound_index & 0xffff);
	s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + playing->loop.track_index;
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	c_class_219e90 *controller = controller_get(sound->controller_index);
	real scale = playing->source.scale;
	s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_51ebd4)->pitch_modifiers[playback->playback_index].pitch_bounds;
	real lower = (real)pitch_bounds->lower;
	real pitch = ((real)pitch_bounds->upper - lower) * track->gain + playing->pitch + lower;
	s_decibels track_value = *(s_decibels *)&playing->track_value;
	bool primary = track->sound_index == sound_index;
	s_looping_channel_properties properties = {{0}, {0}};
	s_decibels gain_sum = *(s_decibels *)&playing->source.unknown08 + (track_value + *(s_decibels *)&gain);
	properties.gain_bits = function_1251e0(playback, *(long *)&gain_sum, scale);
	properties.effects.effect = *(short *)((byte *)track_definition + 0x3c);
	if (properties.effects.effect)
		properties.effects.flags |= 1;
	properties.controller_index = definition->flags & 0x20 ? sound->controller_index : NONE;
	s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short *)((byte *)arg_58ecd0 + 2)];
	properties.pitch = pitch - (real)bounds->unknown00;
	if (playing->sound_class & 2)
	{
		byte const *promotion = (byte const *)function_221810((char)playback->unknown02[0]);
		real doppler;
		if (sound->controller_index != NONE)
		{
			c_class_219e90 *source_controller = controller_get(sound->controller_index);
			doppler = source_controller->definition_index != NONE ? source_controller->listener_values[playing->listener_index] : 0.f;
		}
		else
			doppler = function_12a9d0(playing->listener_index, &playing->source.spatial);
		properties.pitch += *(real const *)(promotion + 0x48) * spatialization->doppler_scale * doppler;
	}
	function_12a1b0(voice_index, playing, spatialization, &properties);
	if (!TEST_FIELD_BIT(playing->channel_initialized))
	{
		s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		function_21f8a0(((s_looping_voice_view *)g_4e6378)[voice_index].channel_index, &properties, &properties.effects.playback);
		function_21f720(&properties.effects.impulse);
		sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
		if (definition->flags & 0x20)
		{
			char synch_count = NONE;
			if (controller->definition_index != NONE)
			{
				synch_count = controller->synch_count;
				--controller->synch_count;
				controller->synch_playback = false;
			}
			playing->loop.synch_state = synch_count;
		}
		playing->channel_initialized = true;
	}
	else
	{
		if (playing->state == 2 || playing->state == 3 || playing->state == 1)
		{
			short channel = ((s_looping_voice_view *)g_4e6378)[playing->channel_index].channel_index;
			short channel_state = ((s_looping_driver_channel *)g_51ebe4)[channel].state;
			if (!TEST_FIELD_BIT(playing->transition_pending) &&
				(channel_state != 3 || (byte)looping_sound_track_has_next_sound(track, track_definition)))
			{
				dword *seed = &g_4e7408->seed;
				if (definition->flags & 0x30)
					seed = primary ? &track->field_8_4 : &playing->loop.field_8_4;
				short permutation_index = playing->permutation_index;
				long next_chunk;
				if (track_sound_permutation(playing) && playing->current_chunk_index < track_sound_permutation(playing)->chunk_count - 1)
					next_chunk = playing->current_chunk_index + 1;
				else
					next_chunk = NONE;
				bool last_chunk = (short)next_chunk == NONE;
				if (!(playing->loop.flags & 1) && primary && (byte)looping_sound_track_has_next_sound(track, track_definition))
				{
					if (last_chunk || (looping_sound_track_transition_requires_stop(track) &&
						TEST_FIELD_BIT(((s_looping_chunk_tables *)g_51ebd4)->chunks[track_sound_permutation(playing)->first_chunk + playing->current_chunk_index].transition_boundary)))
					{
						if (function_21c190(sound, track, voice->sound_index, seed))
							return;
						arg_58ecd0 = track_sound_pitch_range(playing);
						playing->transition_pending = true;
						goto prepare_chunk;
					}
				}
				else if (last_chunk)
				{
					if (!(definition->flags & 2))
					{
						dword permutations = primary ? looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, playing->pitch_range_index, false) : playing->loop.permutations;
						permutation_index = function_219110((s_set_ref *)playback, playing->pitch_range_index, &permutations, playing->permutation_index, seed, NULL, false);
						if (primary)
							looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, playing->pitch_range_index, permutations, permutation_index);
						else
							playing->loop.permutations = permutations;
						next_chunk = 0;
					}
					else
					{
						playing->state = 4;
						if (primary)
							sound->flags |= 8;
						permutation_index = NONE;
					}
				}
				if (permutation_index != NONE)
				{
					sound_playback_set_chunk(voice->sound_index, playing->definition_index, playing->pitch_range_index, (short)permutation_index, (short)next_chunk);
					playing->transition_pending = true;
				}
				else
				{
					word_flags_set(&playing->flags, 6, true); /* stop requested */
					function_12a420(voice_index);
				}
			}
prepare_chunk:
			if (TEST_FIELD_BIT(playing->transition_pending))
			{
				s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
				s_looping_track_sound *voice_sound = track_sound_get(g_4e637c, voice->sound_index);
				if ((byte)function_125e60(voice_sound) && channel_state != 3)
				{
					sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
					playing->transition_pending = false;
					if (primary && !(byte)looping_sound_track_has_next_sound(track, track_definition) &&
						(short)function_219290((s_permutation_group *)permutation, playing->current_chunk_index) == NONE)
					{
						if (playing->state == 1)
							playing->state = 2;
						else if (playing->state == 3)
							playing->state = 4;
					}
				}
			}
		}
		else
		{
			word_flags_set(&playing->flags, 6, true); /* stop requested */
			function_12a420(voice_index);
		}
		s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		function_21fa80(((s_looping_voice_view *)g_4e6378)[voice_index].channel_index, &properties, &properties.effects.playback, false);
	}
	if (primary)
	{
		playing->loop.field_8_4 = track->field_8_4;
		playing->loop.permutations = track->permutations;
	}
}

struct s_sound_location_source;
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position);
real function_192d70(real minimum, real maximum, real distance);
point3f *function_142700(transform4x3f const *matrix, point3f const *point, point3f *out);
real function_30bf0(vector3f *vector);
void function_192ce0(point3f const *direction, real *gains, bool linear);
// MiniMax S (11-20): no new form, no lower score (597): retail reads the flags byte after the four pushes and masks it with the constant 1 there, where this build hoists the byte load to the entry; four explicit listener-gain stores instead of the memset score 767.
// MiniMax B (11-20): no new form, no lower score (597): the entry still hoists the flags byte into BL where retail masks it with 1 after the pushes (reading `alternate` inside the definition guard reproduces retail's entry but measures 615) and the track loop still holds the index in ESI, the track definition in EBP and NONE in EBX where retail keeps the index in memory, the track in EBP and NONE in ESI; what still differs is that entry mask, the creation arm's compare order and the track loop's register roles.
// score 495 (was 506): Frame 0x3c agrees (2504/2518 B). At +0x4 this build still reads the request byte
// into BL before saving EBP (retail saves EBP first, compares the requested state before admitting the
// definition, and loads the request byte after that gate with 1 in EBX). In the track loop state is now
// in EBX and NONE/old_end in ESI with the loop tail aligned, while track_definition still holds EBP
// instead of track. Earlier at 597: the trials test the fallback result's dependence on definition
// admission and availability while keeping the lookup, creation and playback paths intact.
// Earlier at 597 (was 597): Retail delays the request-byte load until after the definition test, then keeps one in EBX. The track and state register roles still differ.
// Earlier score 597 (was 597): retail length recovered; saved-register order, record homes, energy-loop
// MiniMax G (11-20): no new form, no lower score (597): the entry still differs - retail tests the state before the definition index and reads the flags byte inside the definition guard, masking it with 1 kept in ebx, while this build reads the flags byte into bl at the top and computes the alternate flag before the guard; a constant-one local is folded away and swapping the two top statements changes nothing.
// Earlier: retail length recovered; saved-register order, record homes, energy-loop
// Earlier at 597 (was 597): retail length recovered; saved-register order, record homes, energy-loop
// [r153: see the m3 lane 12 r153 entry at the end of this note]
// padding and track/state ownership remain. Round 439: entry tag/handle/record/all-record
// declarations and entry Boolean declarations 716/716/716/716/716 reduced; alternate before
// initial result 694 reduced, 597 plain (kept); independent request state 811 reduced;
// complete geometry output scope 716 reduced (unchanged reduced control 716, full 615).
// MiniMax I (11-16): no new form, no lower score (597): the track loop's register roles are still this build's -
// retail holds the state in EBX, NONE in ESI and the track in EBP where this build holds NONE in EBX, the index
// in ESI and the track definition in EBP - and the entry still hoists the flags byte into BL where retail masks it
// with 1 after the pushes; the forms listed below score 590 or more.
// MiniMax C (11-14): no new form, no lower score (597): the entry still hoists the flags byte into BL where retail masks it with 1 after the pushes, and the track loop's register roles are still this build's; the form that reads `alternate` inside the definition guard measures 615 and is not kept.
// MiniMax S (11-11): no new form, no lower score (597); the entry still hoists the flags byte into BL where retail masks it with 1 after the pushes, and the known remaining deltas are the creation compare's order, the source copy from EDX into ESI, the gains clear in retail's store form and the track loop's register roles; reading `alternate` inside the definition guard reproduces retail's entry but measures 615.
// MiniMax H (11-14): no new form, no lower score (597): the entry still hoists the flags byte into BL where retail
// masks it with 1 after the pushes, and the saved-register order, the record homes, the energy loop's padding and
// the track and state ownership still differ.
// MiniMax E (11-16): no new form, no lower score (597): the entry still hoists the flags byte into BL where
// retail masks it with 1 after the pushes, and the saved-register order, the record homes, the energy loop's
// padding and the track and state ownership still differ; the form that reads `alternate` inside the definition
// guard measures 615 and is not kept.
// MiniMax S (11-16): no new form; the length 2518 agrees but the track loop's registers
// still differ - retail holds the state in EBX, the NONE state in ESI and the track in EBP, while this build
// holds NONE in EBX, the index in ESI and the track definition in EBP - and the entry's flag mask and the gains
// clear still use this build's forms.
// MiniMax A (11-18): no new form, no lower score (597): the entry still hoists the flags byte into BL where retail
// masks it with 1 after the pushes, and the track loop's register roles are still this build's - retail holds the
// state in ebx, the NONE state in esi and the track in ebp, where this build holds NONE in ebx, the index in esi and
// the track definition in ebp; the form that reads `alternate` inside the definition guard measures 615 and is not kept.
// MiniMax C (11-14): no new form, no lower score (597): the entry still hoists the flags byte into BL where retail masks it with 1 after the pushes, and the track loop's register roles are still this build's; the form that reads `alternate` inside the definition guard measures 615 and is not kept.
// MiniMax S (11-11): no new form, no lower score (597); the entry still hoists the flags byte into BL where retail masks it with 1 after the pushes, and the known remaining deltas are the creation compare's order, the source copy from EDX into ESI, the gains clear in retail's store form and the track loop's register roles; reading `alternate` inside the definition guard reproduces retail's entry but measures 615.
// MiniMax E (11-05): no new form, no lower score; the alternate mask spelled `(flags & 1) == 1`
// scores 749 and is reverted. Retail's parameter order is ours (arg1 definition index, arg6 state,
// arg7 flags, eight stack args); only the entry's mask carrier differs - ours hoists the raw flags
// byte into BL before the pushes, retail masks it with 1 after them and keeps it in a stack slot.
// At 615: the entry and the homes through the creation call still differ, the gains
// clear uses retail's store form (retail stores [ebp+0xc4..] from eax), the energy loop keeps its
// padding jump in retail, the track loop holds the state in EBX and the track in EBP, and the
// impulse bits are still tested twice unmerged with the field_c_4 = 0 reload.
// At 615: entry and homes retail's through the creation call; the gains clear (memset's
// lea form, retail stores [ebp+0xc4..] from eax), the energy loop's padding (jmp + 8 bytes in retail), state held
// Same causes, as an earlier note put them: entry and homes retail's through the creation call; the gains
// clear (memset's lea form, retail stores [ebp+0xc4..] from eax), the energy loop's padding (jmp + 8 bytes in
// retail), state held
// in EBX and track (not track_definition/i) in EBP in the track loop, the impulse bits tested twice unmerged and
// the field_c_4 = 0 reload still differ.
// Round 166 (kept): single exit with `else result = true` last, lookup_identifier in place of reassigning
// identifier, creation as `else if ((1 << state) & 3) {...; result = index != NONE; }` then `if (index != NONE)`,
// release exits as nested if/else, second gain loop rolled, bool track_alternate, TEST_FIELD_BIT shift tests
// for flags bits 1/2: 723 -> 709. With a `goto done` for the not-allowed path and `else result = false` 614 (a goto
// is kept only with a match); not-allowed early `return result` 720 (inline `mov al, bl` exit); `if (index == NONE)
// result = false` in the creation arm 711; `else if (created) result = false` 625 (flag tested afterwards, not
// kept); creation-failure `return false` 761 (zero constant back in EBX).
// Tried: combine_sources renamed 744f (no change); SET_FLAG ternaries and a chained
// `next_state = field_c_4 = 0` identical; a `= 0.f` clear loop 714f (xorps); track before track_definition 645;
// impulse bits from the field at each use 646 (retail's double tests, but computed at each use); bool-typed
// alternate-state comparisons 679 (retail's setne/cmp form, 4 fewer instructions shift the tail); the pitch
// modifier's lower/upper as a {lower, upper} member at +8 read through a pointer 614 (retail's `lea [esi+eax*4+8]`
// at all four pitch sites; 0x21b940 77 -> 74, 0x21b0e0/0x21c400 unchanged; under the keep bar); track definition
// read at each use 807; `!TEST_FIELD_BIT(flags & 1)` start test 614.
// frame 0x3c agrees; definition/identifier, result and alternate homes still differ.
// MiniMax A (11-18): no new form, no lower score (597): the track loop's registers still differ - retail holds the state in ebx, NONE in esi and the track in ebp, while this build holds NONE in ebx, the index in esi and the track definition in ebp - and the request byte still occupies BL before the saved registers; the earlier rounds' forms of these measure 590 or more.
// MiniMax H (11-12): no new form, no lower score (597); the update block's register and slot layout are unchanged.
// Earlier: frame 0x3c and retail length recovered by the availability guard join;
// definition/identifier carriers and flag/result lifetimes still differ.
// The fixed four-entry energy traversal is rolled; both gain loops rolled 795, listener loop alone 798,
// entry-result region 788, full result/single exit 792; direct impulse fields/shared setter/field setter
// 781/776/781; derived lookup key in either form 775, key with energy loop 770, entry with energy 772.
// Round 178: partial definition/availability guard joins 751/748; native track/playback/
// both cursors 799/754/779; canonical scalar names 759; readonly tag 759; definition
// join with both cursors 781. On the availability join: creation arms 773, derived key
// 763, playback cursor 771, creation/key 772. Availability-only join kept at plain 748;
// the five-point playback-only gain is below the retention gate.
// Earlier: frame 0x38 versus 0x3c, definition/identifier carriers, later flag and result lifetimes differed.
// Round 398: full-width result/combine/created storage, seven subsets
// 776/775/775/772/775/774/792; all three as bytes 777. Complete original result
// producers, widths, observations, loop bodies and exits restored.
// J185: per-track signed byte/short/long/dword 748/723/763/763; corresponding outer+track widths 748/756/773/773.
// Signed short per-track truth kept at full 723. On it, word result/combine/created subsets 773/768/737/769/738/728/770;
// complete word truth carriers 778. Original result/combine/created/outer widths, all producers, calls and loops restored.
// Round 189: Entry-only true exit join 764; delayed initial state result 766; fallback-only state
// result 764 (loses a caller); joined result-home names 764. Existing guarded/direct old-end fade
// helper 824/722; with entry join 815/764. One-point gain rejected; original body restored.
// Lane 13 round 24 (previous note 709, was 723): the not-allowed path as one `goto done` to the single exit with `else
// result = false` after the creation 615 (kept; one goto to a single exit is allowed now). On it: the replacement pitch
// bounds through a bounds pointer 615; track before track definition 615; both 615; the loop index named track_index
// 615; the impulse bits through flag_set_12a1b0 615.
// Lane 5 round 113 (previous note 615, was 709; plain, --fast is off here): distance declared before maximum 615
// (retail swaps their dead-parameter homes 0x54/0x60); impulse states from `(byte)flags & 1` 699; memset on
// &listener_gains 615; the seed as a ternary 653 (aligned 221 against 249, NONE moves to ESI as retail);
// next_definition/local_2e47c8 at the loop top 698.
// Round 442: alternate inside definition guard, combination result set by its test, creation truth
// from the lookup result, seven subsets 716/739/725/752/743/758/749 reduced; complete truth graph
// with alternate inside availability 791 (loses a caller). Reduced control 694, full 597.
// Original truth producers and body restored; entry flags occupy BL instead of retail's true EBX.
// Lane 18 round 17 (an LTCG link of this file's generated unit, 86 objects, equal to the full listing; 611 there for
// 615): the gains cleared by four `= 0.f` stores 641 at 2516 bytes (retail's direct [ebp+0xc4] stores, but from
// xorps/movss where retail stores eax = 0 as integers, so the clear is not a float store); memset with
// `4 * sizeof(real)` 611 (identical); `(definition->flags & 0x80) != 0` 611; `created = true` before the creation
// call 611; re-measured: memset of &listener_gains[0] 611 (listed above as memset on &listener_gains).
// Round 498: Alternate computed after source update/inside track phase/after acquisition,
// bool/short per-track carriers 730/744, 786/743, 782/742; direct parameter bits at both
// consumers 794/736 (exact-only). Reduced control 694, full 597. Frame/register and record/track
// homes remain; original parameter-derived producer, widths and body restored.
// Round 502: complete reused native class-word/request-mask payloads, short/word
// and byte/word combinations 694/694/702/694/702/702/694/694 against reduced control 694.
// Original parameter observations and complete body restored; entry/result and record/track homes remain.
// Round 289: native previous/next transition carriers char/long, short/long, long/char,
// long/short, char/char, short/short, char/short, short/char: 669/644/626/657/645/651/658/655.
// Original state graph restored; entry truth ownership and record/track homes remain.
// Round 248: Existing find/create boundary, reused lower-pitch value and plain energy-input cursor,
// seven subsets then both gain-input cursors: 668/597/668/680/745/680/745/723.
// Original late lookup/create pair, pitch observations, indexed gain loops and complete body restored.
// P252: Fixed four-gain ordinal as short/word/byte/signed byte 722 each; the same four with the complete
// normalization scale produced after energy 746 each (unchanged reduced control 694, full baseline 597).
// Original ordinal, scale lifetime and complete body restored; entry truth, record/track homes and loop
// alignment remain.
// Round 473: Native impulse-mask byte/word/signed-byte/short domains, then
// paired alternate-mask domains: 682/669/698/689/684/641/701/687.
// Reduced control 694; full 597. Plain paired-word/word/byte/paired-byte
// 658/661/672/675; all restored; entry truth and record/track homes remain.
// Round 308: native persisted sound/outer-tag/track-tag flag domains, seven subsets then guarded alternate,
// Round 308: 740/748/647/795/716/740/786/772 reduced (control 694); track fields alone plain 643,
// Round 308: against full 597. All real record declarations and executable body restored; entry true/flags
// Round 308: and record/track ownership remain.
// Round 370: Actual byte/char/word/short request-flag formals 617/617/601/601;
// paired with signed-word class payload 617/617/601/601 (fast control equals full 597).
// All three declarations and original body restored; entry true/flags, record/track homes and loop padding remain.
// DL245: Frame 0x3c and retail length agree; entry true/flags ownership, record/track homes and energy-loop alignment remain. Seed conditional value with bool/byte/short/word track truth 613/613/644/642; two explicit seed arms 613/613/644/642. Both forms regress; all RNG state identities, original seed producer, truth types, transitions, gains and body restored.
// F336: Paired initial/replacement state publication from their actual selected values,
// char/char, short/short, long/long, dword/dword, char/short, short/char, long/char, char/long:
// 694/693/693/693/690/697/697/690 (fast control 694, full 597). NOT kept: at most four reduced points;
// the wider forms also shorten the reduced extent farther from retail. Complete original body restored.
// M332: Actual attenuation distance/limit/floor scalar lexical identities, seven subsets,
// then complete normalization identities: 694/694/694/694/694/694/694/694 reduced, tying control 694 (full 597).
// Distance/maximum homes and entry true/flags remain; original complete body restored.
// N342: Terminal end/impulse truth pair byte/char/short/long 694/694/682/688 reduced;
// ordinary-end complements 694/694/682/688 (control 694, full 597). NOT kept: wider
// predicate storage has no byte match; native entry true/flags and record/track homes remain.
// F349: Existing source-record flag fields at copy/attenuation/release consumers,
// subsets 1..7, then immutable attenuation tail: 694 each (fast control 694, full 597).
// Original aliases, tail and full body restored; entry true/flags and record/track homes remain.
// B387: Existing byte-flag writer at all three final publication sites, seven subsets,
// then all with masked native truth arguments: 694 each (reduced control 694, full 597).
// Original complete body restored; entry true/flags, record/track homes and loop padding remain.
// P298: Independent energy/output ordinals, two do/do identities 597/597;
// for/do, do/for, for/for and while counterparts 672/724/769/672/724/769.
// Original loops and complete body restored; entry true/flags and record/track homes remain.
// M343: Complete pending-valued return graph, bool/byte/short/long direct initial state test
// 668/668/799/793; default-true state-test counterparts 755/755/800/794.
// All regress; original completion polarity, sole exit and complete body restored.
// NOT kept: all outcomes regress; wider domains grow the frame to 0x40.
// Lane 14 r57 (plain, from 597): `alternate` declared inside the definition guard 615 at 2500 bytes (the entry is
// then retail's to +0x6c: result first, EBX = 1 shared by the alternate mask and the true stores; the source copy
// keeps the pointer in ESI where retail copies it from EDX, which shifts the energy loops' padding); with `distance`
// renamed to sort after maximum/minimum 615 (no home moves); inside the availability block 596 at 2518 bytes; with
// distance declared before maximum 596; after the definition lookup 602.
// M343: Complete pending-valued return graph, bool/byte/short/long direct initial state test
// 668/668/799/793; default-true state-test counterparts 755/755/800/794.
// All regress; original completion polarity, sole exit and complete body restored.
// NOT kept: all outcomes regress; wider domains grow the frame to 0x40.
// J246: Actual lookup-missing/existing outcomes own dispatch and track creation,
// bool/byte/short/long channels: 740/740/736/748 and 740/740/736/748.
// NOT kept: all regress at 2518 bytes/frame 0x3c; entry flags/true and record/track
// homes remain. Original branch-owned creation flag and complete body restored.
// J249: Native source transfer through memcpy at entry/definition guard/availability guard/
// after lookup 597/615/596/602; corresponding memmove 734/720/765/765, losing matched
// 0x18a7b0 (117/117/124/124) and raising 0x21d630. NOT kept: the one-point memcpy gain
// is below the gate; overlap-safe transfer disturbs the native entry and caller contract.
// Coordinated __stdcall on the original/native-guard graph 597/615: same code curves.
// Original full body, transfer, lifetimes and all three declarations restored; native
// true/flags, record/scalar homes and energy/track ownership remain.
// B406: Completed acquisition supplies admission and return, bool/byte/short/long
// success 749/734/778/782; complementary pending outcomes 732/732/775/780. All regress;
// original branch-owned result, persistent input truth and complete body restored.
// B408: Actual primary definition/sound/input record reference subsets 1..7: 694f each;
// complete bindings with overlap-safe source transfer 780f (control 694f, full 597).
// NOT kept: entry true/flags and record/track homes do not recover; transfer grows frame
// to 0x40. Original roots, copy, qualifiers and complete body restored.
// P306: Actual track/track-tag/pitch-entry references, seven subsets, then read-only
// selected tag/pitch receivers: 694 each, tying reduced control (full 597). NOT kept:
// no gain or match; original body restored. Entry true/flags and record/track homes remain.
// M353: Complete per-track availability bool/byte/short/long conjunction results
// 680/680/671/680; conditional values 679/679/685/685 fast (control 694; full 597).
// NOT kept: retail first copies alternate, then clears only the unavailable path;
// complete-result stores differ. Original producer, widths and whole body restored.
// Y581: Raw zero/one alternate mask, mutable byte/word/long/dword
// 674/749/675/675; immutable counterparts 674/749/675/675 reduced (control 694,
// full 597). NOT kept: frame grows from 0x3c to 0x40/0x44; entry true/flags and
// record/track homes remain. Original Boolean producer and complete body restored.
// J257: One complete repeated stopping/continuing classification across result, release and track tests, bool/byte/short/long:
// 729/761/790/780/761/761/790/780. NOT kept: no byte match; shared terminal classification does not recover native entry truth and record/track ownership.
// Original executable source restored; allocation gaps remain.
// DH371: Actual definition/system/copy/listener/normalization/release/track-init/start
// Boolean guard results: 694/694/734/694/694/694/694/670 reduced (control 694, full 597).
// NOT kept: unmatched one-use outcomes, including the reduced-only 670; original complete
// body restored. Entry true/flags, record/scalar homes and track/state ownership remain.
// N398: Coherent byte/char/word/short/long/dword/int/uint returned truth and result carrier; reduced control 694, full 597 694/694/810/810/815/815/815/815.
// NOT kept: no byte equality or eligible native-shape gain; original complete body restored.
// M3 lane 4 r167 (plain; rank on the register-masked aligned count, 102 for the kept 597): alternate read inside the definition
// guard as bool 615 (2500 bytes, 767 instructions as retail, masked 89, first difference +0x1c: retail's `mov ebx, 1` hoisted constant and
// flags in memory appear; a score rise, not kept); as a byte 698 with combine_sources/lookup id as if/else (2492 bytes, masked 91, frame
// 0x40); read through the source-flags bitfield view on flags 615, with the two later flags tests through it too 615 (masked 90); if/else
// combine_sources alone 630 (2499 bytes, masked 94). One-file link (reduced, 694 for 597; aligned/shape): gains clear through a zeroed
// 16-byte local struct assigned to the field, reals or longs, 721/729 (direct [ebp+0xc4] stores from a zero register, as retail); chained
// `= 0.f` 744; memset through a real pointer or a byte offset 717 (same as the alternate form). Next: the bool form's masked list
// (index/created compare order, source in EDX copied to ESI for the rep movs, the track loop's per-iteration homes).
// Round 154 (m3 lane 5, plain). On the definition-guard alternate (615, 2500 bytes; its 18 missing bytes are retail's
// `mov esi, edx` before the copy and the gains clear, 7 bytes shorter as memset's `lea` form): track before track_definition
// 615; the gains cleared by four `= 0.f` stores 643 (2518 bytes, but xorps frees EAX and the next block's registers rotate);
// the impulse bits tested from the field at each of the four sets 689 (2494 bytes, first difference +0x2); `if (index ==
// NONE) result = false` in the creation arm in place of the final `else result = false` 711. On the original: alternate
// inside the availability block with track before track_definition 596 (2518 bytes). In the track loop retail holds
// `state` in EBX at the loop top (reloaded at the latch, stored to sound->state from BL), NONE in ESI, track in EBP and the
// constant 1 in EBX across the start arm (`test bl, cl`, `push ebx`, `mov [edi + 0xae], bx`); ours holds NONE in EBX and
// track_definition in EBP and spills track and state, and the start arm's field_c_4 = 0 is stored and reloaded in retail.
// w14K (11-06) statement walk against retail (fast with callers and callees: 597, the full score): every field offset,
// condition direction, callee and argument, loop and switch shape agrees; no logic error found. One behaviour difference
// stays: on the availability-fail path (0x21a289/0x21a294/0x21a29f -> 0x21ac18) retail returns the stack byte [esp+0x11],
// which that path never writes (0x21a2f6 and 0x21ac13 write it later), while `state == 2` is stored to [esp+0xd] at 0x21a261
// and never read. So retail has a separate `bool stopping = state == 2` and an unset `result` there; ours returns state == 2.
// Written that way (`bool stopping = state == 2; bool result;` with the two later `state == 2` tests via `stopping`) it
// reproduces the dead store and the 0x11 read: 645 (reduced 679), with `alternate` declared inside the definition guard
// (retail computes it after 0x21a26a) 637 / reduced 671 at 2500 bytes. Not kept: it returns an uninitialised bool and the
// length moves off retail's 2518. Tried (full-like list): the track-transition test as `!looping_sound_track_has_next_sound(
// track, track_definition)` 673 (not inlined, `call 0x21a050`; retail has none), the old-end fade as function_126df0(1,
// NONE, old_end, duration) 739 (a call; retail inlines its fade-out half), looping_track_get(index, i) 704, the source flag
// bits through s_type_99c531's own flag1..flag3 instead of the s_looping_source_flags view 597 (same).
// Lane 12 r102 (plain): `distance` renamed `source_distance` 597 and declared before `maximum` 597 (identical code:
// retail keeps maximum/minimum in the dead `source` slot 0x60 and the distance in the `sound_flags` slot 0x54, ours the
// other way round; neither the name nor the declaration order moves them); alternate inside the definition guard 615 (as
// lane 4 r167: retail's code to +0x1c, then the creation compare comes after the two stores and `source` rides in ESI
// where retail loads it into EDX and copies it to ESI), with the source copy as memcpy 615 (identical); alternate inside
// the availability block alone 596 (2518 bytes, first difference +0x1c).
// M3 lane 10 r89 (plain; positional, stack-masked/register-masked aligned 307/163 at 597): retail materialises
// the constant 1 in EBX after the definition test (`mov ebx, 1; and al, bl`, then `mov [result], bl`, `mov eax,
// ebx; shl eax, cl`, `state = 1` from EBX) where ours keeps the flags byte in BL from the entry. With alternate
// inside the definition guard (re-measured 615 at 2500 bytes, 767 instructions as retail, 293/148), EBX = 1 is
// retail's; on that: `created = true` before the creation call 615 (lane 18's form, 611 on the old base); `bool alternate = flags & 1;` 615; `result =
// true` before the lookup call 620; `created` declared before the lookup 619; the source through a const local
// for the flag test and the copy 615. Left on the guard form: the creation compare after the two stores, source
// loaded into ESI where retail uses EDX then copies it, the gains clear in memset's lea form, state in EBX and
// NONE in ESI at the track loop (ours NONE in EBX).
// Lane 14 r81 (fast with callers and callees, control 597 as the full check; second number the register-masked
// aligned count, 197 for 597): the two impulse truths as dword values 598 (197); impulse_states read after the two
// truths 598 (2508 bytes, 195). Re-measured: alternate inside the definition guard 615 plain (2500 bytes, as listed;
// the fast image gives 716 at 2455 bytes for it, so screen guard forms plain); the four impulse sets through
// flag_set_12a1b0 597 (same code); the four sets through the existing bit_vector_set (the mask is a per-state bit
// vector) 617 (2544 bytes, 300); diagnostic, reverted: the gains cleared by assigning a zeroed four-real aggregate 727
// (still `lea` plus a stack copy, not retail's direct stores). Retail reads the
// track flags twice (a byte for `& 1`, a dword for the shifted bits) and tests each truth twice without threading;
// every form here threads the second test into the first.
// Round 111 (m3 lane 9, fast with callers, callees and the file's other availability users, control 597): the availability
// test through the real sound_system_available() (0x125a60, which retail inlines here) 597 (same code); re-measured on this
// base (lane 13 r24's bounds pointer): the replacement pitch through matched sibling 0x21b940's `s_short_bounds *bounds` with a
// named lower 597, without it 597 (register-masked aligned 199 -> 198); the four impulse updates as conditional assignments 597
// (same code); both gain loops as
// plain for loops 769 (2596 bytes); the maximum or the minimum as a default with an `if` override 620 each; same code: the
// minimum clamp as `if (!(minimum > 0.001f)) minimum = 0.001f;`, the maximum as an if/else. Diagnostic only (the private availability copy is shared with contributor code): that copy
// reshaped to 0x125a60's `if (...) return 1; return 0;` gives the same code. Left: the track loop's registers (retail state EBX,
// NONE ESI, track EBP, index and track definition in memory; ours NONE EBX, index ESI, track definition EBP).
// Round 113 (m3 lane 9, plain; masked = register- and stack-masked aligned count, 163 at 597): the final listener test
// through a pointer to the sound's source 596 (retail reads the tail maximum at [eax+0x38] off the pushed source pointer;
// this gives that line, under the keep bar); that with the listed `alternate` inside the definition guard 615 (a
// re-measure of its score; 2500 B, masked 147);
// the start block's `field_c_4 = 0; next_state = field_c_4;` written at the end of each arm (the compiler merges them
// back) 658 (2506 B, masked 127: the track pointer then takes EBP as in retail, track_definition ESI, NONE EBX); all three
// 681 (2490 B, masked 113; left: the gains clear in memset's lea form, state not reloaded into EBX at the update test,
// the start arm's constant 1 not in EBX, the alternate compares as int neg/sbb where retail compares bytes, the impulse
// bits threaded); the one-use start_with_fade bool written into its test 648 (2506 B); one source pointer for every
// source use in the index block 770 (2484 B); the arm resets with the final-test source pointer 658 (2506 B, masked 126).
// MiniMax G (11-13): no new form, no lower score (597): the track loop's registers still differ - retail holds
// the state in ebx, NONE in esi and the track in ebp with the index and the track definition in memory, while
// this build holds NONE in ebx, the index in esi and the track definition in ebp; the forms in the note below
// all score 596 or more.
// P459: Independent update-on-start and two publication request-bit outcomes, seven subsets and all fixed Boolean producers:
// 735/767/781/769/780/777/776/776. NOT kept: native true/raw-flags ownership and record/track homes not recovered; original complete body restored.
// M3 lane 7 r161 (fast with callers and callees = full 597; plain where marked): the second impulse truth computed after
// the first truth's two sets 667 (2497 B); the track flags read once into a dword local with each truth written at its
// two tests 669 (2510 B, frame 0x38: retail's unthreaded double tests, but dword-wide), TEST_FIELD_BIT at each test
// the same code; the four sets through flag_set_12a1b0 with the truth expression as each argument 675 (frame 0x38;
// the alternate pair is then retail's `and al, 1` / `test al, al`); `previous` read first and `next` taken from it 597
// (other code); the replacement fade as `if (state == 0) { if (flags & 1) ... } else 0.5f` 595 (retail's block order
// there; an arm swap, lead only); on that, alternate_end assigned last in each end-arm branch 649 (2525 B), the inlined
// fade-out half's looping bit through the existing word-flag setter 0xbfe40 (matched 0x126df0's spelling of the same
// store) 590; that setter alone 592 plain (that block's store order is then retail's; 5 points, under the keep bar). On
// the setter form: the fade duration read in place 636 (2500 B), the normalization scale as a ternary 681, one pointer to
// the listener gains for the clear and the sum 727 (2488 B), the one-use current_alternate bool written into its test
// 645 (the named bool is what gives retail's byte compare there); same code: chained `next_state = field_c_4 = value` at
// all three sites, sound_class's bit cleared through 0xbfe40, the listener matrix passed in place, impulse_states as long.
// M3 lane 6 r182 (fast with callers and callees, control = full 597; second number the register- and stack-masked aligned
// count, 163 for 597): the track loop's index as `short` 623 (2503 B, 154); the three alternate-state tests through one
// inline bool helper `((1 << state) & 0x58) != 0` 636 (2508 B, 153: retail's setne/byte compare at all three, the tail then
// shifts); `local_2e47c8` renamed impulse_definition 597 (same code: names do not move the 0x1c/0x20/0x24 homes); the
// old-end fade's looping bit through 0xbfe40 592 (161, as lane 7 r161; under the keep bar). Compile-only finding: the gains
// clear as `for (short listener_index = 0; listener_index < 4; ++listener_index) gains[i] = 0.f;` is retail's `xor` plus four
// direct dword stores (a long counter gives xorps/movss, memset the `lea` form); on the setter form it is 667 (2518 B, 158:
// the clear exact, the source-copy `mov esi, edx` then unpaired). Chain on the setter form, each retail's code where it
// acts, positional score up because the length moves: + short clear loop + bool helper 731 (2508 B, 148); + `alternate`
// inside the definition guard 722 (2492 B, 136 fast; entry exact to +0x68); + `created = true` before the creation call
// 722 (140). Left on the chain: the creation compare order, source in EDX copied to ESI, the energy loop's padding, state
// in EBX before the track loop, the track loop's register roles (track EBP, NONE ESI), the start arm's shared tail.
// MiniMax S (11-14): no new form, no lower score (597): the track loop's registers still differ - retail holds the
// state in ebx, NONE in esi and the track in ebp, while this build holds NONE in ebx, the index in esi and the track
// definition in ebp; the forms listed below score 590 or more.
// P525: Actual initialized/hardware/enabled full-byte field allocation, seven unsigned
// graphs then complete signed allocation: eight reduced 694 (control 694, full 597).
// NOT kept: native entry true/flags and record/track homes remain; original admission fields and complete body restored.
// Round 248 (m3 lane 3, plain; 0x18a7b0 and 0x21d630 stay matched): `alternate` inside the definition guard re-measured 615
// at 2500 bytes (entry and EBX = 1 as retail; the gain clear forms its address first where retail stores zero at
// [ebp+0xc4..], and the source pointer goes straight to ESI where retail copies it from EDX); on that form `distance`
// declared before `maximum` 615, `created = true` before the creation call 615, both 615 (the same code); `track_alternate`
// as one direct expression in place of the preset-then-clear form 662 (2503 bytes), on today's body 614 (2519 bytes).
// P562: Initial result from false-default/state-admission or true-default/state-
// rejection, bool/byte/short/long: 791/770/768/787/791/770/768/787 reduced (control 694,
// full 597). NOT kept: no equality or native true/flags recovery; original
// initial state test, completion polarity and whole body restored.
// P591: Complete reused start/resume classification after request-state adjustment,
// bool/byte/short/long in both polarities: 755/755/746/727/755/755/746/727. NOT kept: all regress
// against calibrated 597; original repeated tests and full body restored. Entry true/flags and record homes remain.
// M3 lane 1 r114 (plain): retail stores the start arm's field_c_4 = 0 and reloads it for next_state (a store written
// in each arm and merged); only `field_c_4 = 0` written at the end of each arm, next_state after the arms, 681 (2475 B:
// the constant is threaded into both arms, no reload). `track_alternate` as one `alternate && (... != NONE || ...)`
// expression 614 (2519 B); the impulse bits through the existing flag_set_12a1b0 597 (same code); `total` declared
// before `scale` 598; `previous` read before `next` and used for the first table index 597. Diagnostics (reverted):
// `(void)&index;` and a read through `long const *index_reference = &index;` give identical code (the index stays in
// ESI; the address does not keep it in memory).
// Invalid definition first 782; state-derived result on unavailable path 779;
// shifted start request bit 705; conditional alternate store 595 (NOT kept:
// two points and seven bytes short); conditional request stores 611; all
// conditional stores 609; joined request stores 661; three-bit write 675.
// Entry flags still occupy BL, and the record and track homes differ.
// MiniMax D (11-17): no new form, no lower score (597 plain, 694 on the reduced image): the track
// loop's registers still differ - retail holds the state in ebx, NONE in esi and the track in ebp with the index and the
// track definition in memory, while this build holds NONE in ebx, the index in esi and the track definition in ebp; the
// start arm's constant 1 still does not sit in ebx, the alternate compares still turn into int neg/sbb where retail
// compares bytes, and the forms the earlier rounds list (the old-end fade's looping bit through the existing 0xbfe40
// setter, the alternate inside the definition guard, one source pointer for every source use) measure 590 or more.
// The request byte still occupies BL before the saved registers.
// Alternate from explicit branches 597; normal-track complement 731; independent
// resume request 735; conditional state selection 597; shared low-three request bits
// 733; mask for both closing bit tests 623; four decision names 597; decision and
// track-mode names 597. Normal-track carrier with separate resume gates 768.
// NOT kept: the shared request mask raises the score and demotes a caller in the preview.
// MiniMax C (11-17): no new form, no lower score (597): the track loop's registers still differ - retail holds the state in ebx, NONE in esi and the track in ebp, while this build holds NONE in ebx, the index in esi and the track definition in ebp; the creation compare order, the source copied from edx to esi, the energy loop's padding and the start arm's shared tail also differ, and the earlier rounds' forms of these score 590 or more.
// M3 lane 15 r105 (plain with 0x21be20; aligned/masked = difflib counts with addresses / also registers masked, 261/134 at
// 597): the old-end fade's looping bit through the existing 0xbfe40 setter re-measured 592 (aligned 260), and on it: `alternate`
// inside the definition guard 615 (2500 B, aligned 248, masked 119); track before track_definition 592; memset of
// `&listener_gains[0]` 592 (same code); the seed as a ternary 610 (2504 B, aligned 228, masked 115). --fast builds this body
// at 694 (2471 B), so screen it plain. Left: the entry's flags byte in BL (retail EBX = 1 after the pushes), the gains clear
// (retail stores from a zeroed register at [ebp+0xc4..]), the source copy through EDX and the track loop's register roles.
// M3 lane 2 r104 (fast with callers and callees, control 597 = the full check; the three counts are aligned exact /
// stack-masked / register-masked differing instructions, 336/307/163 at 597). Lead, NOT kept (each piece is a form kept
// only with a match): 519 at 2518 bytes (the plain check agrees; 290/274/139), the first 200 instructions retail's but
// for the sound pointer's slot (0x1c for 0x20), from three pieces together: `alternate` declared inside the definition
// guard; the gains clear as `for (short listener_index = 0; listener_index < 4; ++listener_index)
// sound->listener_gains[listener_index] = 0.f;` (the file's matched clears are memset calls); and `if (index == NONE)
// result = false;` after `created = true` in the creation arm with the join's `else result = false` left in place (a
// repeated test). The last piece gives retail's creation block (`cmp eax, -1` ahead of the two stores, `je` to the far
// result store), the source pointer in EDX copied to ESI for the copy, the `lea` order at the 0x142700 call and the
// energy loop's padding. The arm's test alone 595, with the guard 624, the guard alone 615, the clear alone 667, guard
// and clear 697; the diff is build/r104/lead-21a250-b3.patch.
// Other spellings of the creation failure on guard + clear (697): the arm's test with no else at the join 729 (the
// creation arm moves out of line); the arm's `result = false; goto done` with no join test 739 (0x192d70 is then
// expanded), with the join kept 709; `result = index != NONE` in the arm with / without the join's else 638 / 698;
// `if (index != NONE) result = true` in the arm 591; an empty `if (index == NONE) { }` 697 (same code); the join as
// `if (!created || index != NONE)` 748, as `if (result)` after the arm's test 729, as `if (created && index == NONE)
// result = false; else` 739; the join's else as `else if (created) result = false` with / without the arm's test
// 519 (the lead's code) / 691; without the goto: that else 722, the arm's test with no else 739, `result = index !=
// NONE` 712; a pool local for the sound lookup 697 and `created = true` ahead of the creation call 697 (same code).
// On the plain body: the arm's test with no else, or with `goto done`, 750 each; the else-if-created join without the
// goto 640; `result = index != NONE` with no else 747, with the guard 709.
// On the lead (519): the start arm's `field_c_4 = 0; next_state = field_c_4;` at the end of each arm 581 (2506 B,
// 253/238/103: the track then takes EBP as retail), only the first of them in each arm 602 (2475 B); the old-end
// fade's looping bit through 0xbfe40 514; the replacement fade's arms swapped 517; the final listener test through a
// source pointer 518; 0x21b940's bounds pointer 519; the three alternate-state tests through one inline bool helper
// 558 (2508 B, 280/264/129); those five 553, all six 580 (2498 B, 233/220/85), with track declared ahead of
// track_definition 586 (2478 B, 219/205/81; build/r104/lead-21a250-b4.patch). Without the arm's test the same stacks
// read 715 (guard, clear and the per-arm stores, 318/288/111) and 733 (plus the five, 299/270/93).
// The impulse bits on the lead: through flag_set_12a1b0 with the two bools, or as conditional expressions, 519 (same
// code: the second test of each pair is still threaded); the truth written as each helper argument 615 (frame 0x38),
// 581 on the six-form stack; the second bool computed after the first pair 606 on that stack; built from zero with
// every bit a conditional on the field expression (`impulse_states = 0;`, then bit 0 -> 1, bit 1 -> 4 and 0x40, bit 2
// -> 8 and 0x20) 610 (frame 0x38, 330/265/104: retail's separate byte load of the flags for bit 0, its unthreaded
// double tests and NONE in ESI, but next_definition loses its home); the first bit alone from zero 557 (298/279/133);
// the first bit as a bool conversion 570 (frame 0x38); the last four as conditional expressions on the field
// expression 615. The two state bytes as 8-bit bit-fields 597, on the lead 519 (same code).
// The six forms with track declared first and the from-zero impulse bits 554 (2510 B, frame 0x3c, 234/221/83, 763
// instructions for retail's 767): state is then held in EBX from the release test on and reloaded at the latch as in
// retail, and both start calls share the hoisted seed push. On that stack, same code each (554): the track block's
// base in a local (declared before or after the track pointer), the element address through byte arithmetic, the
// index declared outside the `for`, `i++`, one index variable for the gain loops and the track loop, old_end declared
// at the top of the loop body; seed declared ahead of the two pointers 555.
// Left on that stack: track_definition takes ESI from the loop top to the transition walk where retail keeps it in
// EDX and its home (reloaded after each call) with NONE in ESI; old_end then takes EBX where retail has ESI and the
// constant 1 in EBX; the start arm's shared tail (retail stores the zero and reloads it); i and track_definition
// hold each other's homes (0x54/0x50, retail 0x50/0x54).
// M3 lane 5 r206 (plain): in the track loop retail keeps the index in memory, the track in EBP and NONE in ESI (ours: index
// ESI, track definition EBP, NONE EBX). The loop index as `short` 623 (2503 B); track_alternate as one direct `alternate &&
// (... != NONE || ... || (flags & 0x14))` expression 614 (2519 B); the seed pointer chosen after track_alternate 629 (2508 B);
// track_alternate computed after the created block 641; track_definition declared after the track and seed pointers 596
// (a declaration move under the keep bar).
// M3 lane 12 r153 ("fast" = the reduced image with 0x128020, 0x126df0, 0x126c30, 0x127d00, 0x21be20 and 0x21b0e0's
// callers on the checked list, 597 at 2518 bytes as the full check; second pair the aligned exact / register-masked
// counts, 307 / 161 for 597). Diagnostics first (reverted): `(short)0` for every `(short)i` argument 671 (2486 B), the
// track definition and NONE keep EBP / EBX, so the loop index's uses are not what holds NONE out of ESI; the track
// definition written as `definition->tracks[i]` at each use 797 (2647 B, NONE EDI, no spilled pointer forms), the track
// written as the indexed storage element at each use 732 (2636 B, 294 / 149). New forms: the three state pairs through an
// inline `track_state_set(track, state)` setter 597 (same code); the replacement fade as one call, `if (state != 0 ||
// (flags & 1)) function_126df0(1, replacement, NONE, state != 0 ? 0.5f : fade_in);` 634 (2523 B, 273 / 142: NONE then
// takes ESI as in retail, the start arm holds the constant 1 in EBX as retail, the index leaves ESI; but the ternary's
// value goes through a stack temporary, frame 0x40); the start arm's `field_c_4 = 0; next_state = field_c_4;` written at
// the end of each of its two arms 658 (2506 B, 271 / 125: the track takes EBP as in retail, the track definition ESI,
// NONE EBX); that with the one-call fade 664 (2518 B, 259 / 145, NONE back in EBX); that with the fade's arms swapped
// (`if (state == 0) { if (flags & 1) ... } else ... 0.5f`) 658 (2506 B, 266 / 120); the arm swap alone re-measured 595
// (300 / 157, lane 7 r161's form). Retail holds NONE in ESI, the track in EBP and the state in EBX across the loop top,
// with the track definition in the sound-flags home; no form here gives both the track in EBP and NONE in ESI.
// Y643: successive request shifts 605; two masked stores 661; playback byte carried through all three stores 597; one
// store for the last two bits 661; one store for all three bits 680; guarded alternate and successive shifts 642;
// guarded alternate and carried playback byte 644; guarded alternate and two masked stores 689.
// NOT kept: Carrying the stored byte ties 597 while shortening the body by eight bytes. The guard-scoped forms
// recover the saved-register prefix through +0x1c but raise the score. The other publication forms shorten the body
// and raise the score.
// Transition walk with prior phase read first 597, candidate tag read once 678,
// impulse phase handled first 597, and signed short transition phase 657.
// With alternate read after the definition guard, the same forms score 615/701/615/632.
// Separate playback state initialized at entry/definition guard/availability/lookup
// 734/732/723/690. Promote after finding or creating the sound, assignment/conditional
// 725/714; inside the valid-sound block 725/745. NOT kept: all grow the frame to 0x40
// and regress the matched caller. The early BL load and track-loop state home still differ.
// MiniMax B (11-19): no new form, no lower score (597): retail keeps the track loop's index in memory, the track in EBP
// and NONE in ESI, where this build holds the index in ESI, the track definition in EBP and NONE in EBX, so the track's
// base and the constant 1 land in the other registers; the 519 form needs the creation arm's `result = false; goto done`
// and the join's `else if (created) result = false`, which the coordinator does not keep.
// Shared byte flag setter on the three final playback bits, subsets 1 through 7:
// 597/597/597/598/598/598/598. All three with alternate under the definition guard 613.
// NOT kept: the guarded form restores the saved-register prefix and then differs at +0x1c,
// but shortens to 2500 bytes and raises the score. The request and track-state homes still differ.
// Final request bits tested by direct mask, second/third/both 592/598/617.
// Clear path first for alternate/second/third/all 600/600/597/603.
// All clear-first with both mask tests 619. NOT kept: the five-point reduction
// shortens the body by seven bytes and leaves the early BL load.
// Lookup miss first with a creation guard, state test first, result in each arm, or positive creation gate 607/645/607/607.
// The initial result store and the availability exit use the same frame byte after the EDI push.
// With alternate scoped to the definition guard 630/630/598/630. NOT kept: the per-arm result reaches retail length and recovers the saves but raises the score.
// Alternate request at record admission/update publication/retained-voice branch 760/780/780.
// Direct bit at both consumers 788, shared bit test 788, rejection at track use 757,
// admission at track use 757, track result from the complete test 745.
// NOT kept: all grow the frame to 0x40 and raise the score. The early BL load and record/track homes remain.
// Creation from lookup miss, retained existing decision, original lookup index
// and miss-first creation 740/740/740/740. With alternate decoded after the
// definition test, 731/731/725/731. The latter recover the entry to +0x1c
// but the acquisition outcome then uses different stores and the scores rise.
// Stopped state set from the resume bit 737, same with alternate decoded inside the definition guard 663.
// Active/pending/both phase snapshots 597/597/597. Late alternate-phase mask
// with direct, active, pending, both, or both and predecessor-first table input
// 650/650/650/650/650. The entry request-byte register and track homes still differ.
// Fallback from both inputs, with or without guarded alternate 762/773. Shared definition test, with or without
// guarded alternate 780/769. Stopped-state assignment under the definition gate, with or without guarded
// alternate 631/622. Direct missing/unavailable exits, with alternate between or after the gates 804/792. NOT
// kept: every form raises the score and the original saved-register sequence is still missing.
// MiniMax C (11-20): no new form, no lower score (597): retail masks the flags byte with 1 after the pushes and keeps
// the alternate byte at [esp+0x13] after the definition_index test, this build hoists the flag into BL before the
// test; the form that reads `alternate` inside the definition guard measures 615 and is not kept, and the track loop
// still exchanges the index and the NONE with retail's roles.
// M3 lane 14 r139 (H2M_FAST with 0x128020, 0x21b0e0, 0x126df0, 0x126c30, 0x127d00 and the matched callees on the list;
// control 597, aligned 336 exact / 161 register-masked rows; scores positional / exact / masked): `alternate` read
// inside the definition guard re-measured 615 / 322 / 146 (2500 B: the first 68 rows are then retail's, the constant 1
// in EBX and the flags tested in their home). On that form: the creation arm written first (`if (index == NONE) { ...
// create ... } else if (...) state = 1;`) 630 / 334 / 158; the listener gains cleared by four assignments 643 / 350 /
// 149 (2518 B); the source copied with memcpy 615 (same code; on main's body 597, same code); the track pointer
// declared ahead of the track definition 615 / 321 / 146 (on main's body 597 / 335 / 161); the seed pointer chosen by
// one conditional expression 653 / 287 / 122 (2488 B, saved with the guard form as build/r139/lead-21a250.patch: the
// best aligned count so far, not kept, positional above 597); the release test with the playing count first 613 / 328
// / 152; the track count in a local 619 / 383 / 152 (frame 0x40). Reading from retail's listing: positionally the body
// agrees up to the release test, where retail loads state into EBX (`mov ebx, [state]; cmp ebx, 2`) and keeps it there
// across the track loop (reloaded at the latch), with the track in EBP, the track definition spilled to the dead
// second parameter's home and NONE loaded into ESI inside each pass after the seed pointer; this build keeps the index
// and the track definition in ESI / EBP. Retail also copies the source pointer from EDX into ESI for the aggregate
// copy (this build loads it straight into ESI) and clears the four listener gains without forming their address.
// M3 lane 5 r238 (h2m fast with callers and callees, control 597 = the full check; aligned exact / register-masked rows
// 336 / 165). Lane 2 r104's stack replayed on today's file (alternate inside the definition guard, the short-counted
// gains clear, the creation arm's `if (index == NONE) result = false;`, the per-arm state stores, the fade's looping
// bit through word_flags_set, the alternate-state helper, the bounds pointer, the swapped fade arms, a source pointer
// for the final listener test, track declared ahead of the track definition): 586 at 2478 B, aligned 219 / 83, the
// first 226 instructions retail's. Reading of what is left there: retail loads `state` into EBX at the release test
// and reloads it at the latch, keeps the loop index and the track definition in the dead parameter homes ([esp+0x50],
// [esp+0x54]) and re-reads them after each call, and gives ESI / EDI to values of one region each (the seed base, NONE,
// the old end sound, the start sound index, the impulse states); this build keeps the index or the track definition
// and NONE in callee-saved registers for the whole pass. Retail's start arm stores `field_c_4 = 0` and reads the field
// back for `next_state` (`mov byte ptr [ebp + 0xc], 0` / `mov al, [ebp + 0xc]`), which no spelling here reproduces.
// The pieces alone: alternate inside the guard 615 (2500 B; 322 / 150), the short-counted clear 667 (361 / 162), both
// 697. Body unchanged.
// M3 lane 7 r221 (plain with 0x18a7b0, 0x21d630, 0x21bd00, 0x21aeb0, 0x21cf80 and 0x21d060, all MATCH; control 597).
// Re-measured: `alternate` inside the availability block 596 (2518 B, aligned 336), inside the definition guard 615 (2500
// B, aligned 322), lane 5 r238's replay of lane 2 r104's stack 586 (2478 B, aligned 219). New: on the guard form the pool
// data named once for the sound lookup 615 (same code); the creation arm testing its own result (`if (index == NONE) {
// result = false; goto done; }`, the join's test and its else dropped) 750 (2504 B), with the guard 711 (2518 B); the
// four impulse-bit sets through the existing setter 0xbfe20 (link-time inlined) 597 on main and 586 on the replay (same
// code each: the second test of each pair is still threaded). Body unchanged.
// M3 lane 6 r239 (fast with the callers 0x18a7b0/0x21d630 and 15 callees, control 597, aligned 267): `seed` declared ahead
// of the two track pointers 596; impulse_states' bit 0 as `(flags & 1) != 0` 648 (2524 B); on the old-end fade's looping
// bit through function_0bfe40 (592, as listed): the seed first 600, a pointer to the sound's source for the final listener
// test 591, that with 0x21b940's bounds pointer 591, that with track ahead of track_definition 591. Reading: retail's
// constant 1 sits in EBX across the start arm because EBX holds `state` there and state is dead in that arm (state == 0
// threads past the `state != 2` test); this build holds NONE in EBX for the whole pass. Body unchanged.
// M3 lane 11 r165 (fast screen with the two callers and the matched callees, control 597 at 2518 B). The allocator ranks
// the track definition's whole-loop range at 132 (576 for its 24 referencing blocks less 444 for the 64 blocks it is
// only live through) and gives it EBP, the last free callee-saved register; the old-end sound ranks 120. With the track
// definition ranked below the old-end sound (a forced order, not source) the count is 501, and with it ranked last the
// aligned rows fall by a third, leaving the entry's flags byte, the alternate compares and the constant 1: so 13
// points between those two ranges are what a source form has to move. Retail reuses `state`'s parameter home for the
// last listener test's float argument, which is why `state` sits in EBX from the latch to the final store. Forms: the
// three state pairs through a member setter of the track record 597 (same code); the old-end fade as an unguarded call
// to 0x126df0 779 (2400 B, stays a call), guarded 739 (re-measured); the start test as two nested ifs 597 (same code);
// the start sound named once for its test and both start calls 597; the track's short index named once for the six
// calls 597. Diagnostics, removed at once: a forced re-read of field_c_4 in the start arm gives retail's store, reload,
// store but each arm keeps its own copy and nothing else moves (597); a private forced-inline copy of 0x126df0's text
// at the old-end fade 595, so the hand-written block is already that expansion's code; in this loop the link expands a
// 0x126df0 call at the loop top or under one `if` and calls it under two, while retail's old-end fade sits under
// three. Body unchanged.
// M3 lane 12 r189 (reduced-image screen with the two callers and the matched callees listed, control 597 as the full
// check; with only the callers listed the image reads 694). Forms aimed at the track definition's reference count: the
// track's flags read once into a local at the top of the pass 688 (frame +12), the same local declared after the
// alternate test 684 (frame +12); the fade-in duration named once at the top of the start arm for its three uses 618
// (aligned rows 512 -> 430 at retail's frame); the start arm's two state stores as one value (`field_c_4 = 0;
// next_state = 0;`) 597 (same code); the old-end fade's duration read at its use with no local 635 (frame -4); the end
// sound index named ahead of the start test 597 (same code). Body unchanged.
// Lane AO r3 (fast with the two callers and 17 callees, control 597 at 2518 B): the creation arm tested first (`if
// (index == NONE)`, the 0x10 test in its else) 607; both energy loops as `for` loops 769 (2596 B); the floor clamp as an
// `if` 703 (2500 B); the three state pairs as chained assignments 597 (same code); the lookup identifier set by an `if`
// 669; the transition walk without its reference pointer (offset tested, the field read at each use) 589 at 2522 B, NOT
// kept: retail keeps the reference's NULL test (`add eax, edx; je`) and the length moves away; the gains array declared
// at the head of the combine block 597 (same code), with `alternate` inside the definition guard 615. Body unchanged.
// M3 lane 1 r171 (fast screen with the two callers and 13 callees, control 597; the allocator gives the entry's flags
// byte EBX at priority 31 over the entry blocks, where retail holds the constant 1 there): `alternate` as `(flags & 1) ?
// true : false` 597 (same code); `bool alternate = flags & 1;` 597 (same code); `result` declared above `alternate` 597
// (same code); the resume test as `state == 0 && (flags & 0x10)` 632 (2499 B); the missing-definition path as an early
// `return true` in place of the final else 779 (2497 B). Body unchanged.
// M3 lane 4 r265 (plain, control 597): the constant 1 is one allocator candidate from the entry into the loop's
// start block, live across the whole loop, so it is never given a register; retail reloads EBX = 1 inside that
// block (flag test, the start call's 1, the fade curve, the fade-in call's 1) and holds it at the entry. Tried:
// the two guards joined with && 782 (2489 B, 0x18a7b0 lost); `created` declared above `combine_sources` 632;
// `result = true` ahead of the lookup call 600; the start block's arms swapped (fade arm first) 646; `alternate`
// inside the definition guard with `result = true` ahead of the lookup 620 (2500 B). Body unchanged.
// M3 lane 16 r197 (H2M_FAST with 0x21aeb0, 0x127d00, 0x21b940, 0x21be20, 0x126df0, 0x21bd00, 0x21cf80, 0x21d060,
// 0x192d70, 0x12abe0 and 0x21b070: control 597; without them the reduced image builds 694). Allocator reading: the flags
// parameter takes EBX at the lowest priority and no constant-one candidate is formed; a forced-ranking search over 24
// single decisions found none that lowers the count. Forms: `result` declared ahead of `alternate` 597 (same code); the
// source copy through memcpy 597 (same code); `alternate` inside the definition guard 615 (2500 B, listed; aligned 328
// against 342, retail's entry with EBX = 1), with memcpy as well 615; the listener-gain clear as four zero stores 705
// (2518 B), as a plain zeroing loop 705, the four stores with `alternate` in the guard 643 (2518 B; retail's clear is four
// stores relative to the sound, with no lea). Body unchanged.
// M3 lane 14 r165 (fast screen with 0x21aeb0, 0x127d00, 0x21b940, 0x21be20, 0x126df0, 0x21bd00, 0x21cf80, 0x21d060, 0x192d70,
// 0x12abe0 and 0x21b070: control 597 at 2518 B, masked aligned rows 163). `alternate` inside the definition guard
// re-measured 615 (2500 B, masked 148): its entry is retail's to +0x30 (the flags byte after the gate, EBX = 1); the
// rest moves. Forms: `distance` declared ahead of `maximum` 597, `position` ahead of `gain` 597 (both the same code);
// the minimum floor as an `if` 703 (2500 B); the track loop's index as `short` 623 (2503 B); `alternate` as the
// `dword` `flags & 1` with `track_alternate = alternate != 0` 662 (2508 B, frame 0x44). Body unchanged.
// M3 lane 2 r162 (fast screen with 0x21aeb0, 0x127d00, 0x21b940, 0x21be20, 0x126df0, 0x21bd00, 0x21cf80, 0x21d060, 0x192d70,
// 0x12abe0 and 0x21b070; control 597 at 2518 B). The track's seed pointer chosen by an if/else 613 (2504 B); the old-end
// fade's looping bit through the existing 0xbfe40 setter re-measured 592 (under the keep bar), with the seed if/else 610
// (2504 B); the one-use start-with-fade bool written into its test 648 (2506 B), with the setter 643; the distance test
// written `minimum < distance` 597 (same code). `alternate` inside the definition guard re-measured 615 (2500 B; entry
// exact to the creation call, then the creation compare order, the source copy registers and the gains clear's `lea`).
// Body unchanged.
// M3 lane 13 r172 (fast screen with the two callers and the eleven matched callees of r162's list; control 597 at 2518 B,
// register- and stack-masked aligned 163). Aimed at the start arm's store and reload of the state field and at the track
// definition's reference count: the start arm's `next_state` read through the table (`((track type *)sound->
// track_storage)[i].field_c_4`) after the pointer's store 732 (2606 B, masked 185), the store through the table and the
// read through the pointer 732 (same code: the entry address is formed again and the value is still forwarded), the
// same re-read in the creation block as well 719 (2606 B); every track-definition access through `definition->tracks[i]`
// with no pointer local 797 (2647 B, masked 221); the seed pointer as a ternary 613 (2504 B, the listed if/else's
// code); the old-end lookup made inside the fade arm, ahead of its start call, 631 (2518 B, masked 172: retail makes it
// ahead of the looping-bit test). Body unchanged.
// M3 lane 7 r247 (H2M_FAST with the eleven callees of r162's list; control 597 at 2518 B, aligned 336). Retail's entry
// re-read: the result's `state == 2` comes first, the definition test second, and the alternate flag is formed between
// that test and the availability test from the flags byte in memory, masked with a 1 held in EBX. `alternate` declared
// inside the definition guard (the listed 615 form, 2500 B, aligned 322) is that entry through the lookup call; on it the
// gains clear as four zero stores or as a counted zeroing loop 643 (2518 B, aligned 350; the four stores on main's body
// re-measured 705), `alternate` declared at the top and assigned in the guard 615 (same code), `bool alternate = flags & 1;`
// 615 (same code); `alternate` declared inside the availability test 596 (2518 B, aligned 336: the flags byte back in BL,
// first difference +0x1c). Left on the 615 form, in order: the creation call's `cmp eax, -1` two instructions late; the
// source pointer loaded straight into ESI where retail loads it into EDX and copies it to ESI for the aggregate copy
// (retail's pool base takes ESI); the gains clear's `lea`; two swapped float cells (+0x54, +0x60); then the track loop's
// roles as listed. Body unchanged.
// DL281: The early flags load into BL and the later track-register allocation remain. Existing tag references,
// explicit valid-offset scope, positive replacement admission, nested crossfade, grouped fade eligibility,
// missing-end continue and paired timed/ordinary end arms each 597. End-mode-first dispatch 643.
// Optional definition for both listener bounds 716, selected together with the lookup key 769.
// Retail reselects the successor table on both edges of the phase walk. Selecting it
// once at walk entry, after track-mode selection, or on entry to active processing
// scored 653/661/683. Indexing the selected table at both reads 608. For-loop step
// with the two indexed reads 597, with one table 653. Guard-scoped alternate with
// one table or two table selections 680/670. Both moved the first difference to +0x1c.
// M3 lane 8 r259 (H2M_FAST with the eleven callees of r162's list, control 597 at 2518 B, aligned 336):
// a forced-ranking search of 24 single decisions on the guard-scoped `alternate` form (615, retail's entry) found
// nothing below 615. Forms:
// the post-walk `continue` test reading the `current_alternate` bool already computed 674 (2501 B); the track definition
// pointer `const` 597 (same code); the end arm's `current_alternate` as a bool (`!= 0`) 656 (2530 B); the end arm's
// `alternate_end` replaced by a `char end_state` (6 or 2) stored directly 653 (2500 B); the looping definition pointer
// `const` 597 (same code). Body unchanged.
// M3 lane GB r47 (fast with both callers and 12 callees, control 597 at 2518 B; plain-confirmed 501 at 2504 B,
// frame 0x3c, aligned 463 exact / 201 masked, all 12 matched callers/callees MATCH). Held 501 form (-96; review below): caching
// `dword end_flags = track_definition->flags;` in the end arm (4 uses; alone 507) lowers track_definition's
// reference count enough to put `state` into EBX, NONE/old_end into ESI, and align the loop tail, combined with
// `word_flags_set(&playing->flags, 7, true)` (504), `s_short_bounds *bounds` (507), swapped fade arms (505), and
// `s_type_99c531 *stored_source = &sound->source` in the final listener test (506), together 501. Still differs:
// entry flags-byte hoist into BL, track_definition in EBP instead of track (with track in [esp+0x60]), merged
// impulse_states branches, and start-arm field_c_4 store/reload. Other trials (48 fast, not kept): split start
// field_c_4 store 681; impulse_states as ternaries / direct ifs / bit-setter helper 667/675/667, byte
// impulse_states via byte_flags_set 680 (frame 0x40); track_flags across active arm 663 (frame 0x40), both arms
// 631 (frame 0x48), post-walk 622; on end_flags: alternate-state helper 631, guard-scoped alternate 655, clean
// stack + helper 628 (+ guard 690), fade_in local 620, alt_end local 508, start_sound local 507, fade_in +
// alt_end 629 (2486 B, aligned 437: moves track into EBP and track_definition to EDI; with helper/clean 636,
// aligned 416), all track_definition drops 624; on the kept 501 form: no bounds 501, 3-use end_flags 501,
// sound_index local in end arm 501, inline fade-out duration 501, lower local in pitch 501, hoisted stored_source
// 504, four zero listener-gain stores 600, ternary seed 552 (aligned 400 / masked 174), explicit else
// replacement = NONE 608.
// Machine 3 review of GB r47: kept only the two ordinary locals, `end_flags` (4 uses) and the listener test's
// stored source pointer (3 uses): 506 in the fast set with the 13 callers and callees (597 control, 501 for GB's
// form). The loop flag through word_flags_set and the swapped fade arms (503 without the arms, 506 without both)
// are a respelling and a statement order that count only with a match; the bounds pointer gave nothing (506 either
// way). GB's full 501 form is held as a lead. The register notes above describe the 501 form.
// M3 lane 12 r212 (fast screen with the eleven callees of r162's list; control 506 at 2504 B, aligned 294): the three
// alternate-state tests through one file-local __forceinline bool helper 631 (2496 B, aligned 287: retail's setne and
// byte compares at all three; a one-caller helper, lead only); `created = true;` ahead of the creation call 505 (under
// the bar); the lookup's arms as `if (index == NONE) { if (!((1 << state) & 3)) goto done; ... } else if (...)` 516;
// `track_alternate` as one direct expression 615 (2518 B: retail stores `alternate` into the cell first and clears it
// under the test, which is this if form); `track` declared ahead of `track_definition` 615 (2503 B). Allocator reading:
// track_definition (priority 120, 29 references) is coloured when only EBP is free and the loop-wide track gets no
// register; retail has the two the other way round. Body unchanged.
// M3 lane GB r50 (25 fast trials with both callers and 12 callees; control 506 at 2504 B, fr 0x3c, al 306, mk 204):
// `(bool)(((1 << track->field_c_4) & 0x58) != 0)` at both post-walk sites reproduces retail's `setne`/`cmp` byte compares
// without a one-caller helper (631, 2496 B, al 297, mk 187; identical to a bool local 631 and lane 12 r212's helper 631);
// `dword impulse_states = (byte)track_definition->flags & 1` with four unmerged `if (TEST_FIELD_BIT(...))` reproduces
// retail's unmerged impulse branches (615, 2490 B, mk 194; with `(bool)` alt cast 616, mk 177; with bool locals 677;
// as `byte impulse_states` 647); `active_flags` in active arm moves `track` to EBP (631, 2518 B, fr 0x48; + unmerged
// impulse + alt bool 667, fr 0x44, al 278, mk 165; + alt guard 625; + track first 633); `track_flags` loop-wide 688;
// split `next_state = 0` 506; clean unmerged impulse + alt cast + start/fade locals 613, without `end_flags` 598 (mk 164).
// Match-pursuit replay of lane 2 r104's stack on HEAD (`end_flags` + `stored_source` + clean `(bool)` alt cast, no helper):
// 591 (2473 B, fr 0x3c, +0x1c, al 172, mk 115); + unmerged byte impulse 515 (2518/2518 B, fr 0x40, al 208, mk 112;
// + `start_sound` 515, + `fade_in` 576, + `active_flags` 616, without track swap 534, without split start 561); + from-zero
// impulse 559 (fr 0x3c, mk 109); without `end_flags` + unmerged byte impulse 501 (2520 B, 767/767 insns, fr 0x40, mk 100).
// Body unchanged at 506.
// M3 lane 12 r217 (fast screen with the eleven callees of r162's list; control 506 at 2504 B, aligned 294). Entry: with
// both reads of the flags parameter made memory reads (a diagnostic, reverted) the entry turns retail's: the constant
// 1 takes EBX (`mov ebx, 1; and al, bl`) once the flags byte is no longer a register candidate (669 at 2487 B), so
// retail reads that byte from its stack home at each test. Both flag tests through the file's bitfield view of the
// flags word 728; the alternate bit alone through it 506 (same code). Track loop ledger: track_definition ranks 120
// against the loop-wide track's 100, and 160 of its points come from the loop-top block, where the element address is
// formed in place in the variable (five references at weight 2 x 8); retail forms it in a scratch register and keeps
// track_definition in its stack home. The address formed in a named local and then copied 506, through a file-local
// forceinline accessor 506 (the copy folds each time); `definition->tracks` read once ahead of the loop 623 (2518 B,
// aligned 398). Body unchanged.
// M3 lane GA r56 (37 fast trials across 4 batches with both callers and 19 callees, control 506 at 2504/2518 B, al 306,
// mk 204; body unchanged): existing `bit_vector_test(&flags, 0)` alone 506, with bit 4 (`0x10`) 728 (inlining folds
// `&flags`, so `flags` still loads into EBX as a dword; + `byte_flags_set` 728), with `alternate` inside the definition
// guard 680 (+0x1c, 2500 B, al 343, mk 198, retail's `mov ebx, 1; and al, bl`). Track-definition ref-count forms on 506:
// `start_sound` (3 uses) 506; `impulse_flags` + 4 unmerged impulse `if`s 616 (2489 B, mk 193; + `start_sound` 616; +
// `(bool)` alt cast 617); + `alternate_end_sound` 649 (fr 0x38, mk 189; + `(bool)` alt cast 652 at 2518 B; +
// `bit_vector_test` 724/725); `post_flags` (3 uses) 622 (+ `impulse_flags` 631, fr 0x38, mk 184); `fade_in_flag` bool
// 662; hoisted `tracks` base 506 (+ `post_flags` 622); `end` arm `track_sound_idx` 686; `definition_flags` 721;
// `fade_in` (`duration`, 2 uses) hoisted to `else` arm 620 (2518 B; + `start_sound` 506, + `alt_end` 507; + unmerged
// impulse + `(bool)` alt cast 613). `fade_in` in `else` + `alternate_end_sound` moves `track` to EBP and spills
// `track_definition` at retail's 0x3c frame: 629 (2486 B, al 259, mk 203; + `(bool)` alt cast 636, al 251, mk 190; +
// guard-scoped `bit_vector_test` 682, mk 184; + `post_flags` 624/627; + `track` before `track_definition` 648; + byte
// bit-0 init 661 loses EBP; + unmerged impulse 649-702 shrinks frame to 0x38 and loses EBP).
// M3 lane 6 r274 (fast screen with the eleven callees of r162's list; control 506 at 2504 B). Frame reading: the two
// dead parameter homes retail reuses are tried in order of their reference counts, a tie going to the parameter that
// reaches its count first; sound_flags (creation call, then the store to sound_class) reaches 2 ahead of source (flag test,
// then the copy), so its home (+0x54) is tried first and takes track_alternate, maximum and minimum, where retail's
// order is the other way round (source's home +0x60 first: maximum/minimum and track_alternate there, distance and
// the spilled track definition at +0x54, track in EBP). LEAD, match-only (statement order): the sound_class store
// after the source copy gives retail's homes, track definition spilled and track in EBP, 499 (aligned rows 229 -> 210);
// with `alternate` inside the definition guard as well 653 (2488 B, aligned 202). Forms: the 0x10 test as
// `TEST_FIELD_BIT((flags >> 4) & 1)` 728 (one instruction more); `alternate` as `TEST_FIELD_BIT(flags & 1)` 506
// (same code); the sound record through the existing datum_get_inlined 769 (2488 B), with that store moved 769.
// M3 lane 11 r200 (fast screen with the eleven callees of r162's list; control 506 at 2504 B, aligned 294). Allocator
// reading: the loop-wide track loses to track_definition (priority 120, 29 references, only EBP free) and is then split
// into six pieces coloured one by one (8, 3, 3, 3, 5 and 3 references), so no piece holds EBP as retail's whole track
// does. Forms: the track pointer `*const` 506, track_definition as a pointer to const 506, the definition as a pointer
// to const 506, the sound pointer `*const` 506 (all the same code); the three state pairs chained re-measured 506.
// M3 lane GA r61 (35 valid fast trials across 3 batches with 17 matched callers/callees MATCH; control 506 at 2504/2518 B,
// fr 0x3c, al 271, mk 138; body unchanged): on HEAD, real `s_type_99c531` flag bitfields (`flag1`/`flag2`/`flag3`) 506,
// `short`/`word sound_flags` and `s_type_99c531 const *source` (and combined) 506, `start_sound` inside `if (state == 0)`
// 506 (all same code); `sound_source` pointer across copy/combine 708 (2518 B); `dword tf` in impulse block 649 (fr 0x38,
// + `start_sound` 649). On the match-only r104/GB50 stack (`t08`: 512 at 2518 B, fr 0x40, al 190, mk 89, first 215 insns
// verbatim up to +4 frame shift and retail's `+0x60`/`+0x54` dead-home order already intact): `short sound_flags` 512;
// adding `sound_class` after source copy regresses 727 (no `end_flags` 722, no `track` first 727, direct flags 727, no split
// start 747); dropping `end_flags` hits 498 (2520 B, 767/767 insns, fr 0x40, mk 85; + `tf` 549); without split start 561
// (no `end_flags` 552, + chained states 552, no `track` first 517 at mk 87, `tf` 583 at fr 0x38, from-zero impulse 514,
// `start_sound`+`fade_in` 592, `tracks` base 601, creation `goto` 740, `alt_end` without `stored_source` 560, `tf` + `fi`/
// `ae`/`ss` 583..586 at fr 0x38, `tf` + `fi` + `ae` 573 at fr 0x40 mk 85, `tf` + outer `start_sound` + `fade_in` 523 at
// exact 2518 B, fr 0x3c, +0x11c, matching 224 of the first 225 insns and putting `state` in EBX). Body unchanged.
// M3 lane 16 r226 (fast screen with the eleven callees of r162's list; control 506 at 2504 B). Retail forms the pitch
// bounds' address with its +8 (`lea eax, [esi + eax*4 + 8]`) and converts the lower bound once, as the file's matched
// 0x21b940, 0x21b0e0 and 0x21c400 do through an `s_short_bounds *` and a named `lower`: that idiom here 506 (the lea and
// loads are retail's; the block still runs one instruction off because track sits in a frame home); with
// `sound_class` stored after the source copy (lane 6 r274's lead, re-measured alone 499) 499; with `track` declared
// ahead of `track_definition` 612 (2503 B); with `alternate` inside the definition guard 655 (2488 B); with
// `sound_class` after the copy and `track_alternate` declared first in the track loop 624 (2505 B). Body unchanged.
// M3 lane 6 r283 (H2M_FAST with the eleven callees of r162's list, plus 0x18a7b0 and 0x21d630 for the first; control
// 506 at 2504 B): the flags parameter typed byte at the definition and both declarations 558 (2496 B, caller 0x21d630
// 143); `alternate` and the restart bit named inside the definition guard 748 (first +0x1c); the sound_class store
// after the source copy with `(bool)` on the two post-walk alternate compares 626 (2496 B); the walk's next and
// impulse definitions declared after the impulse bits 687 (2493 B); the walk's previous state read first and used to
// index the step tables 630 (2506 B). Body unchanged.
// The typed three-track member scored 506, or 632 with a record cursor supplying the ordinal. Keeping the
// selected sustained, impulse or both tag references until the end of the walk scored 506, 658 and 658.
// Decoding the request inside the definition guard gave 655 for each selection. Routing a single decoded
// handle to one of the two results scored 657. Transferring each impulse out of the sustained result scored 706.
// Lane AO r9 (fast, control 506): the four impulse bits through the existing bit_vector_set 574 (2541 B: the
// address keeps impulse_states in the frame, 0x4c), with the seed as a ternary 613, with the byte bit-0 read 699,
// with the track pointer declared first 574; start_with_fade written into its test 651; the end arm's
// current_alternate as a bool 637; end_flags dropped for the field at each use 596; both 656. Body unchanged.
// Choosing the fade from the selected ending and its impulse scored 601, carrying its channel state
// into that choice 537, choosing the impulse mask with the ending 567, and one selection for the
// sound, mask and state 607. Routing sustained channels first scored 630, ending those tracks before
// a common fade tail 568, selecting the fade time with the ending 638, and sharing the requested and
// configured fade call 598. All retained the 0x3c frame and the early request-byte load at +4.
// The seven-phase sustained mask built by excluding or enabling groups scored 653/654. Testing the
// candidate's three phase groups after finding its reference gave 742. Dispatch by phase, a phase-to-flag table,
// or dispatch by the selected reference offset gave 688/714/662. Building the original mask only on entry to
// the walk gave 656. An eight-entry mask table indexed by the definition flags scored 699. BL still takes the
// request before the definition gate on the forms with the 0x3c frame.
// M3 lane GC r1 (26 compiled fast trials across 2 batches with both callers and 18 matched callees MATCH, 0x21bd00
// unchanged at 2; control 506 at 2504/2518 B, fr 0x3c, 767/767 insns, al 229, mk 86; body unchanged). On HEAD: naming
// `alt_end = track_definition->alternate_end_sound_index` (3 uses, including the weight-16 loop top) moves `track` into
// EBP at retail's 0x3c frame: 633 (2511/2518 B, al 221, mk 71; + `s_short_bounds *bounds`/`lower` 633, al 218, mk 68;
// + `fade_in` at loop top 629, al 202, mk 82; + `end_sound` 659; + `start_sound` 652, + `bounds`/`fade_in` 652; without
// `end_flags` 643 at 2518 B; + `tf` impulse local 678 at fr 0x38; + `start_sound`/`fade_in` without `end_flags` 660).
// Other HEAD forms: `fade_in` at loop top (3 uses) 658 (fr 0x38); inline `has_next_sound` 669 (+ inline `is_alternate` +
// `bounds` + `alt_end` 677); shared inline `max_distance` at combine and final listener check 507 (mk 87); inline
// `track_ref_index` helper 615; `looping_sound_track_definition` bitfield flags + unmerged impulse 615 (mk 86); only
// `field_c_4 = 0` split per start arm with `next_state = field_c_4` after merge 666. On match-pursuit r104/GB50/GA61
// stack (`t08` without `end_flags` + `bounds`/`lower` + `word_flags_set` + swapped fade arms): 498 (2520/2518 B, 767/767
// insns, fr 0x40, al 250, mk 56; the +4 frame is solely `impulse_states` spilling to [esp+0x20] because `track_definition`
// holds ESI across the transition walk; + `has_next_sound`/`alt_end` 541; split `field_c_4 = 0` only 566, mk 65; + `tf`
// 549, mk 59; + `tf` + `start_sound` 593, mk 60; + `tf` + `alt_end` 566 at exact 2518 B, 767/767 insns, al 199, mk 64;
// + `tf` + `start_sound` + `fade_in` 526, mk 61); without split start (`b09` + `bounds`/`word_flags_set`/swapped fade):
// 541 (fr 0x3c, first +0x1c, mk 65), without `end_flags` 538 (fr 0x3c, first +0x1c, mk 63; + `alt_end` 528 at 2518 B).
// M3 lane 8 r275 (H2M_FAST with both callers and 16 callees/siblings, all unchanged in every trial; control 506 at
// 2504 B, aligned differing rows 294; body unchanged). New cause: retail's start arm stores the state byte and reads
// it back (`mov byte [ebp+0xc], 0` / `mov al, [ebp+0xc]` / `mov [ebp+0xd], al`) and the replacement site copies it
// through a second register (`mov cl, al`), so the two state bytes behave as a one-byte record assigned as an
// aggregate: a scalar char assignment is constant-forwarded, an aggregate copy of a one-byte record is not. With the
// two fields as a one-byte record (a char member with char conversion and assignment) and `next_state = field_c_4`
// an aggregate copy: 656 (2502 B, aligned 273): retail's store, reload, store in the start arm and retail's copy at
// the replacement site exactly, and the track pointer takes EBP for the whole loop as in retail; the creation site
// then gets an extra `mov al, cl` where retail stores AL twice. Stacked on it: + `alternate` inside the definition
// guard 686 (2486 B, aligned 261); + the creation arm's `if (index == NONE) result = false;` 697 (aligned 264); + the
// short-counted gains clear 579 (2502 B, aligned 224); + the three alternate-state tests through one inline bool
// helper 588 (2494 B, aligned 216: the first 201 instructions are retail's except the sound pointer's slot); + the
// impulse bits built from zero 575 (2511 B, aligned 241); the five + the bounds pointer with a named lower bound +
// the replacement fade's arms swapped 588 (aligned 208); that without `end_flags` 570 (2511 B, aligned 278: the track
// definition goes back to EBP), + the replacement index assigned in an else arm 616 (2471 B), + impulse bits from
// zero 556 (2507 B, frame 0x38, aligned 301). The 588 stack with the track declared ahead of the track definition
// 586 (2476 B, aligned 183): the state is then held in EBX from the release test and reloaded at the latch as in
// retail with the track in EBP; on that: + impulse bits from zero 567 (aligned 203), + the loop bit through
// word_flags_set 586 (aligned 180, the best aligned count), + word_flags_set + impulse bits from zero without
// `end_flags` 600 (frame 0x38), + the replacement index in an else arm 580 (aligned 184), + the first alternate
// index named in a local 586 (same code), + the seed as a conditional expression 584 (aligned 190, NONE moves to
// ECX). Left on the 586 stack: the track definition holds ESI for the pass where retail keeps it in EDX and the
// second parameter's home, NONE takes EDX at the loop top (retail ESI from the block after the seed) and the old end
// sound EBX (retail ESI, with the constant 1 in EBX). Allocator reading: the track pointer (priority 140) takes EBP
// as the last free register, the track definition is then cut and its loop piece (27 references, priority 142, the
// loop-top block alone +120) is coloured next with only ESI free, ahead of the old end sound (120). A forced-ranking
// search of single decisions on the 588 and 586 stacks (the piece ranked below the old end sound, 60 register picks,
// 36 cut points of the piece) found nothing that gives retail's roles (best 526 positional), so the gap is not one
// count. Every form is above 506: none kept.
// M3 lane GB r65 (29 untried compiled fast trials across 2 batches with both callers and 14 matched callees/siblings
// MATCH, 0x21bd00 unchanged; control 506 at 2504/2518 B, fr 0x3c, 767/767 insns, al 300, mk 181; body unchanged):
// `s_track_phase` one-byte record with scalar `initial_state` at creation drops lane 8 r275's extra `mov al, cl` while
// keeping retail's start reload, replacement `mov cl, al`, and `track=EBP`: 654 (2502 B, al 274; with `s_tag_ref`
// fields 654; + `sound_class` after copy 651, al 260, mk 178); + unmerged byte impulse 528 (2507 B, 767/767 insns, fr
// 0x3c; + `sound_class` after copy 521, mk 172; + retail loop cleanups 599, + `sound_class` after copy 593, mk 156, no
// `end_flags` 596; cleanups without unmerged impulse 669, al 257); without `end_flags` + `track` first 640. On the
// match-pursuit stack (`alternate` in guard, creation `if (index == NONE) result = false;`, short gains clear, loop
// cleanups, `s_track_phase` + scalar creation, unmerged byte impulse): 519 (2501 B, +0x1c, fr 0x3c, mk 127: first 224
// insns verbatim up to `sound` slot +0x1c/+0x20, exact creation/start/replacement/impulse; + `track` first 528; no
// `end_flags` 522; + ternary seed 613, fr 0x40). Cached `dword impulse_flags = track_definition->flags` with
// `(byte)track_definition->flags & 1` and four unmerged tests: on HEAD 616 (+ `alt_end` 653, fr 0x40); with
// `s_track_phase` 529 (+ `sound_class` after copy 522, mk 171; + `alt_end` 659, fr 0x40; + cleanups + `track` first
// 607; `(byte)impulse_flags & 1` 622, fr 0x40); on the match-pursuit stack 520 (+0x1c, fr 0x3c, mk 126; + `track` first
// 528; no `end_flags` 522; + `alt_end` 613, fr 0x40; `(byte)impulse_flags & 1` + `track` first + no `end_flags` 526, fr
// 0x40). On HEAD without `s_track_phase`: `sound_class` after copy + `else replacement = NONE` 606, + unmerged impulse
// 609, + no `end_flags` 592 (2518 B). Body unchanged at 506.
// Lane AO r12 (fast with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506; body unchanged):
// `alternate` as `(byte)flags & 1` 506 and as `flags & 1` 506 (same code); the track seed as an if/else with no
// initialiser 563 (2499 B); the four impulse-bit ifs as two with the combined masks 0x44 and 0x28 633 (2549 B); the
// final listener check through `&sound->source` with no `stored_source` pointer 507; `impulse_states` as `long` 506;
// the sound_class store after the 0x21d060 call 510, after the source copy 499 (r274's lead re-measured; NOT kept: order).
// The sound class read once into a named `short` local for the creation call and the store, at the top or ahead of
// the lookup, 506/506, as `word` 506 (the local folds back into the parameter, so the dead-home order does not move).
// M3 lane 13 r196 (fast with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506 at 2504 B,
// frame 0x3c; body unchanged): the update phase byte read once into a local for the combine test and the store 721
// (2500 B); bit 7 of the definition flags through TEST_FIELD_BIT 710 (2499 B); the end arm's fade-out duration as a
// default plus an `if` 602 (2518 B); the stop test with the playing count first 642 (2520 B); the energy loops'
// counter as `short` 536 (2501 B); `source->audible` without `!= 0`, `minimum < distance` and the clamp written
// `0.001f < minimum` are the same code (506).
// M3 lane 12 r232 (fast with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506):
// `alternate` formed inside the definition guard, re-measured on this body, 655 (2488 B: the entry is retail's for 69
// instructions, EBX = 1 and the flags byte masked after the gate, then the creation compare, the source copy's
// registers and the gains clear differ); `created = true` ahead of the creation call 505 (an order only; retail's
// compare ahead of the stores is not reached); the second impulse bit formed after the first pair of updates, as
// retail orders its shift, 635 (2507 B); the track pointer declared ahead of the track definition 615 (2503 B); no
// `alternate` local, the bit read from the flags at both uses, 762 (2505 B). Body unchanged.
// M3 lane 16 r236 (H2M_FAST with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506 at 2504 B):
// the two energy loops as `for` loops sharing one counter 766 (2596 B); the minimum clamp as `if (minimum <= 0.001f)`
// 723 (2488 B); the two closing flag bits tested as `flags & 2` and `flags & 4` 558 (2496 B); the restart test with
// the state first (`state == 0 && (flags & 0x10)`) 671 (2487 B: the flags byte stops being a register value and the
// constant 1 takes EBX, as with `alternate` inside the definition guard, but `alternate` is still masked ahead of the
// pushes); the creation test as `state == 0 || state == 1` 633 (2500 B). Body unchanged.
// M3 lane 11 r212 (H2M_FAST with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506, aligned
// 294, 138 with registers and stack offsets masked): `alternate` inside the definition guard with `created = true` ahead
// of the creation call 655 (2488 B, aligned 283, masked 129); with the restart test as `state == 0 && (flags & 0x10)`
// instead 657; all three 657; the start-state copy as the chained store `track->next_state = track->field_c_4 = 0;`
// 506 (same code: retail stores the zero and reads the byte back); the fade-start test written in place without the
// `start_with_fade` bool 651 (2503 B, aligned 345). Body unchanged.
// M3 lane 4 r313 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506 at 2504 B):
// the restart bit named at the top beside `alternate` 758 (2504 B); the track loop under a `track_count > 0` guard 507;
// the loop counter declared ahead of `result = false` 506 (same code); the track count named ahead of the loop 638
// (2518 B, first difference +0x2: the frame grows); the loop counter as `short` 639 (2511 B). Reading: after the lookup
// call both builds compare the index ahead of its home store (one block), but after the creation call this build
// compares only after the index and `created` stores where retail compares first, so retail's join test is already in
// the creation call's block when it is scheduled. Body unchanged.
// M3 lane GD r18 (20 compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80,
// 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH; control 506 at 2504/2518 B, fr 0x3c, mk 138; body
// unchanged): on HEAD, dropping `goto done` via `if (index == NONE) result = false;` 746 (2501 B, inlines body ahead of
// creation arm); dropping `track_definition` for hoisted `tracks[i]` 693 (2557 B, fr 0x40, mk 131: moves `track` to EBP
// and spills the element pointer with retail's reload ahead of `0x21b870`, but recomputes after calls) or direct
// `definition->tracks[i]` 773 (2617 B); dropping `track` local 729 (2633 B); real `function_126df0` for old-end fade 776
// (2407 B, stays out of line); `dword impulse_states = 0` with five `TEST_FIELD_BIT` ifs (no byte cast) 631 (2507 B,
// fr 0x38, mk 137: exact retail `mov ecx`/`movzx edi` + four unmerged diamonds); `stopping` bool, inline
// `track_has_alternate`, real `sound_system_available()`, and C++ references for `track_definition`/`track` 506 each
// (same code); inline 5-if impulse helper 631 (same code). On the `s_track_phase` + 5-if stack (without `else result =
// false`): 753 without `goto done` (787 with hoisted `tracks[i]`, 837 without `track`), 735 with `goto done` (fr 0x38,
// mk 170; same 735 with inline impulse, old-end fade or end-arm helpers; 1060 with inline combine helper).
// M3 lane GA r84 (24 compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80,
// 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH; control 506 at 2504/2518 B, +0x4; body unchanged):
// nested `if (index == NONE) { result = false; goto done; }` dropping the outer `if (index != NONE)`: `if (index ==
// NONE)` first 771 (2485 B; + `alternate` in guard 742; + release `goto done` 742; + short clear + `track` first +
// `start_sound` local + late-`alt` unmerged impulse + no `end_flags` 718 at exact 2518/2518 B, first diff +0x74, exact
// `cmp eax, -1` ahead of `index`/`created` stores), `if (index != NONE)` first 746 (2501 B; + `alternate` in guard 647
// moves creation cold after sound; + short clear/`start_sound`/`track` first/late-`alt`/no `end_flags`/cleanups/
// release `goto`/`sound_class` after copy 731..735; + `start_sound` on HEAD 754); early release `goto done` / `return
// result` 600/561; separate `for` energy loops 766 (2596 B); flat/nested `start_sound` local on HEAD 600/506;
// `source_flags` ptr 506; `const track_definition` 506; combined `&&` `track_alternate` 615 (2518 B); one-caller
// `byte_flags_set` helper on final flags 500 (-6, not kept: one-caller helper).
// M3 lane GC r22 (18 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH; control 506 at 2504/2518 B, +0x4, fr 0x3c,
// al 363, mk 213; body unchanged): on HEAD, existing `looping_track_get(index, (short)i)` 699 (2521 B, fr 0x40);
// existing `flag_set_12a1b0` on impulse bits (4-call from byte bit 0) 615 (2490 B, fr 0x3c), 5-call from 0 631 (2507 B,
// fr 0x38), 5-call ahead of `next_definition`/`local_2e47c8` 669 (2497 B, fr 0x40, mk 208), 5-call + `s_short_bounds *` +
// swapped fade arms 629 (2507 B, fr 0x38); `result = true` inside lookup arms 521 (2504 B); `source_update_phase`
// bitfield 641 (2518 B); short-counted gains clear alone 711 (2518 B). On the `s_track_phase` + `flag_set_12a1b0` +
// guard-scoped `alternate` + short clear + `s_short_bounds *` + swapped fade stack: `if (index != NONE)` + nested
// creation exit 752 (fr 0x38; + `end_flags` 747; + `next` after impulse 765, fr 0x40; + `looping_track_get` 773, fr
// 0x3c); outer `if (index != NONE)` + `next` after impulse 724 (2503 B, fr 0x40, mk 196); `if (index == NONE)` first +
// 4-call `flag_set_12a1b0` 717 (exact 2518 B, fr 0x3c, +0xaa: entry verbatim through `0x21cf80`, lookup branch sense
// inverted; + `end_flags` 722; plain `char` 731; + `sound_class` after copy 720, with 5-call 726 at fr 0x38).
// M3 lane 4 r316 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506 at
// 2504 B, 151 differing aligned rows): the two energy loops each with its own counter 506 (same code); the update-phase
// compare with the global byte first 671 (2504 B, 152 rows); the old-end fade's start time read from the fade-in
// duration in place 551 (2500 B, first difference +0x2); the normalization scale as an if/else with no initialiser
// 701 (2488 B); the clamped minimum as its own named local 723 (2488 B, the same as the `if (minimum <= 0.001f)` clamp).
// Reading: at the tail retail loads the result ahead of `pop edi` and ours after it (the same slot). Body unchanged.
// M3 lane 15 r205 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 506 at
// 2504/2518 B, +0x4; body unchanged): `alternate` computed inside the `definition_index != NONE` guard 655 (2488 B,
// first difference +0x1c; it gives retail's entry, where retail holds the constant 1 in EBX and ours keeps the flags
// byte in BL, but the shorter body shifts everything after it); inline track phase helpers for the start arm 506, the
// stop arm 506, both 506, and start + stop + update 506 (same code each time); the combined lookup identifier written
// back into `identifier` in place of `lookup_identifier` 538 (2504 B). Frame reading: `track` takes `source`'s home and
// `track_alternate` takes `sound_flags`'s home, while retail keeps the track pointer in EBP, NONE in ESI and `state` in
// EBX through the loop; those loop register roles are the remaining gap, and each retail-shaped piece tried is
// match-only on its own.
// M3 lane 2 r209 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00,
// 0x21be20 and 0x21b940, all MATCH; control 506 at 2504 B; body unchanged). Allocator ledger on lane GB r65's closest
// stack (519, aligned 288, 97 with registers and stack offsets masked): the track definition pointer ranks 128 and
// the track pointer 124 when only EBP is left, so the definition takes EBP and the track pointer is cut into pieces
// (ESI plus a home). The definition's 128 includes 160 from its five references in the loop-top block (the scaled
// index is built in place: copy, multiply, add) against 32 for the track pointer's single `lea`. A forced-ranking
// search that puts the definition one step below the track pointer gives 620 at frame 0x40 with the track pointer in
// EBP, but the definition's main piece then takes ESI and NONE moves to EBX, so at least two more decisions are open
// (NONE in ESI, the definition in scratch pieces beside its home, the constant 1 in EBX through the start arm). The
// seed written as a conditional expression is the natural form of that flip: 579 (2501 B, frame 0x40, aligned 240,
// masked 87; r65 measured it 613). There the old-end index takes ESI and the track pointer EBP as retail has them,
// and the definition's main piece (102, 26 references) takes EDI ahead of the impulse mask (56), where retail keeps
// the mask in EDI and reloads the definition into EDX after each call; the seed also takes a new frame slot where
// retail's shares the controller parameter's. On that stack: no `end_flags` local 573 (2504 B, masked 84); the track
// pointer declared first 613 (2487 B); the sound class's store after the source copy 740 (2485 B); the impulse bits
// tested from a `dword` copy of the flags 579 (same code). On r65's stack the seed as an if/else with no initialiser
// 579 (the same code as the conditional expression). None is below 506.
// M3 lane GD r34 (25 compiled untried fast trials across 2 batches + plain check across all 45 file functions, both
// callers and layout flippers, all MATCH; control 506 at 2504/2518 B, fr=0x3c, al=306, mk=204): KEPT 506 -> 495 (-11,
// plain confirmed at 2504/2518 B, fr=0x3c, 767/767 insns, al=281, mk=181): existing shared helpers `byte_flags_set` on
// final `sound->flags` (500 alone, -6; matches both closing epilogues `mov [esi+0x50], al; mov al, [esp+0x11]; pop edi`)
// and `word_flags_set(&playing->flags, 7, true)` on old-end fade (503 alone, -3; together 497, -9; restores retail's
// `or byte ptr [edi+4], 0x80` after `fade_end_time = NONE`), retail `if (state == 0)` arm order on replacement fade
// (504 alone, -2; + helpers 495), and `s_short_bounds *bounds` for `&pitch_bounds` (506 alone, al 303, mk 202; restores
// retail's `lea eax, [esi+eax*4+8]; movsx [eax] / [eax+2]`, combined 495 at al=281, mk=181). Other untried trials:
// `playing->flags |= 0x80` 506, typed `s_type_06b94f track_storage[3]` 506, inline `track_sound_get` in active arm 506,
// plain `byte source_update_phase` 506, `word_flags_set` on `sound_class` 495 (same code), `impulse_states` before
// `next_definition` 677, structured nested ifs replacing `continue` (active 631, stop 596 at 2518 B, both 636), on 495:
// 4-call `flag_set_12a1b0` 613 (mk 172), 4-call `bit_vector_set` 686; on GB r65 `s_track_phase` + 4-call `flag_set_12a1b0`
// base 707 (+ `byte_flags_set` 707, + no-continue active 722, + no-continue both + `byte_flags_set` 720 at mk=113, +
// no `end_flags` + `byte_flags_set` 704 at mk=130).
// M3 lane 15 r207 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, all MATCH; control 495 at
// 2504/2518 B, +0x4). Allocator reading: the constant 1 is one candidate from the entry to the end (37 references,
// nearly all immediate operands, live and unreferenced over 121 blocks, priority -614), so it never gets a register and
// the flags parameter's entry piece takes EBX; in the loop the track definition ranks 120 against the track's 100.
// Forms: the seed as a conditional expression 552 (2499 B); the crossfade arm's state store ahead of its sound index
// store 495 (same code); `(bool)` on the two post-walk alternate compares 628 (2496 B); the resume bit through the
// existing `bit_vector_test(&flags, 4)` alone 728; `result = true;` ahead of the `created` declaration 496. Body unchanged.
// M3 lane GD r38 (21 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH; control 495 at 2504/2518 B, fr 0x3c, +0x4;
// body unchanged): on the 495 base (`byte_flags_set`/`word_flags_set` + `state == 0` + `bounds`), `s_track_phase`
// one-byte record with scalar creation 656 (2502 B, al 249, mk 120, `track=EBP`; + `sound_class` after copy 653, al 235,
// `track=EBP`; + inline `is_alternate` bool + `else replacement = NONE` + no `end_flags` 703 at mk 114; + 5-call
// `byte_flags_set` impulse 637); `real distance` before `maximum` 495 and named `lower` 495 (same code each); four
// explicit zero stores for `listener_gains` 594 (2518 B) and long-counted zero loop 712 (2518 B); no `goto done` via
// creation `if (index == NONE) result = false;` 746 (+ guard-scoped `alternate` 644 at +0x1c, `EBX=1`); `else
// replacement = NONE` 608; `fade_curve` before `fade_gain_bits` 499; `byte`/`word` `impulse_states` via existing
// `byte_flags_set` (5-call 648, 4-call 607) and `word_flags_set` (5-call 605). Full retail-shaped stack on 495 (guard
// `alternate` + no `goto` + gains clear + `s_track_phase` + `else replacement` + `is_alternate`): with 5-call
// `flag_set_12a1b0` + `sound_class` after copy 734 / + `distance` first 737 (fr 0x38); with unmerged byte impulse 732
// (no `end_flags` 737), 5-call `byte_flags_set` 714 (exact 2518 B, fr 0x3c, +0x1c), 5-call `word_flags_set` 756.
// M3 lane GC r37 (25 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout; control 495 at 2504/2518 B,
// +0x4, fr 0x3c; body unchanged): on 495, `sound_class` after source copy 488 (2504 B, flips +0x54/+0x60 dead homes,
// `track_definition` stays EBP; NOT kept: statement order and -7 under keep bar), `__forceinline` old-end fade helper
// 495 (same code; plain `inline` outlines at 792, 2391 B, moves `track` to EBP), flipped inner-walk `if/else` 495 (same
// code), no `end_flags` 590 (2518 B), 4-if byte impulse 625 (2488 B), `track_state_is_alternate` helper 628 (2496 B),
// `previous` first in walk init 631 (2506 B), 5-if impulse + no `end_flags` 661 (2518 B, fr 0x38, `impulse_states` EDI).
// On 495-upgraded retail-shaped stacks (`EBX=1`): 4-if byte stack with cached `end_flags` moves `track` to EBP at 748
// (2491 B, fr 0x40; dual-init `s_track_phase`, `previous`-first, and stop-arm `current_sound` local tie 748; `sound_class`
// after copy 746; keeping outer `else result = false` 745 at 2476 B; dropping `end_flags` returns `track_definition` to
// EBP and `fr 0x3c` at 734, 2504 B, +0x1c); 5-if stack (`fr 0x38`, `impulse_states` EDI, `track_definition` EBP) 735
// (dual-init, `previous`-first, `has_alt` bool, `s_track_block` helper, flipped walk `if`, and `current_sound` local all
// tie 735; `track`-first 741; `sound_class` after copy 742).
// M3 lane GB r100 (17 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at 2504/2518 B,
// +0x4, fr 0x3c, al 189, mk 77; body unchanged): on 495, `bool proceed` replacing `goto done`, `memcpy` source copy,
// shared `s_looping_sound_system *` in combine, and `s_track_ref` struct fields all tie 495 (same code); `else return
// result;` 498 (2518 B, al 198, mk 86); nested `if (index == NONE) { result = false; return result; }` 761 (2497 B);
// full 2-arm `__forceinline` copy of `0x126df0` at old-end fade 593 (2518 B); bitfield `s_track_def_flags` + 5-call
// `flag_set_12a1b0` 626 (2507 B, fr 0x38); ternary `SET_BIT` macro 5-call on `impulse_states = 0` 626 (fr 0x38) and
// on closing `sound->flags` 501 (2504 B, confirming `byte_flags_set` at tail); `bool current_alternate` in end arm 631
// (2518 B); `s_track_phase_enum` (`char operator=(char)`) 656 (2502 B, fr 0x3c, al 169, mk 76, `track=EBP`,
// `track_definition=ESI`); on `s_track_phase_enum`: + guard `alternate` + `bool proceed` + short gains clear 716 (2486
// B, fr 0x3c, +0x1c, `EBX=1`, `track=EBP`, `track_definition=ESI`, mk 65), + 5-call `SET_BIT` + `(bool)` alt + `else
// replacement = NONE` 738 (fr 0x38, mk 61; no `end_flags` 735 at mk 59; + `start_sound` + direct fade duration 754 at
// fr 0x34), with nested `return result` 730 (2535 B, fr 0x38). Body unchanged at 495.
// M3 lane GC r41 (26 compiled untried fast trials + 1 repro across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0,
// 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr 0x3c, al 269, mk 156; body unchanged): on HEAD, `s_track_phase_enum` on `field_c_4` alone
// gives 656 (2502 B, fr 0x3c, al 254, `track=EBP`, `track_definition=ESI`, `NONE=EBX`, identical to both fields 656;
// `next_state` alone ties 495), `if (state == 0)` outer block, stop-first `if/else`, `!(state == 2 || (sound->flags &
// 8))`, stop `fade_duration` `if/else` without `continue`, crossfade nested `if` without `continue`, and dropping `tail`
// pointer all tie 495 (same code); `if (index == NONE)` first with `goto done` 505 (2504 B); chained `listener_gains`
// zero assign 594 (2518 B); `dword` gains clear loop 712 (2518 B); hoisted `tracks` ptr 624 (2518 B, fr 0x40). On
// `field_c_4`-only `s_track_phase_enum` + guard `alternate`: 686 (2486 B, +0x1c, fr 0x3c, al 242, `EBX=1`, `track=EBP`;
// + `if (index == NONE)` first 701; + retail stack `bool proceed`/short clear/`(bool)` alt/`else replacement = NONE`/no
// `end_flags` 759, returning `track_definition=EBP`; + 5-call `SET_BIT` 722, + `sound_class` after copy 732 at mk 134,
// + `s_track_def_flags` bitfields 738 at fr 0x38; + 4-call `(byte)flags & 1` 728/723 at mk 139..140; + 5-call
// `bit_vector_set` 751 at fr 0x4c; + `start_sound` local / `if (state == 0)` outer / stop `fade_duration` `if/else` tie
// 722; + hoisted `tracks` 732 at fr 0x40). Body unchanged at 495.
// M3 lane 8 r295 (reduced-image screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080,
// 0x21bd00, 0x21be20 and 0x21b940, all MATCH each run; control 495 at 2504/2518 B). Retail reads the flags parameter
// from its stack home at each test and computes the alternate bit after the NONE test, with the constant 1 in EBX
// (`mov ebx, 1; and al, bl`); ours holds the flags' entry piece in EBX. Forms: the alternate bit declared inside the
// NONE guard 656 (2488 B), the same written `flags & 1` 656, the same with the closing flag store reading the
// parameter 656; declared inside the availability block 494 (2504 B, one point, a moved declaration: not kept);
// declared after the result flag 495 (same code). Body unchanged.
// M3 lane GC r49 (24 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr 0x3c; body unchanged): creation `if (index == NONE) result = false;` inside `else if` keeping
// outer `if (index != NONE)` 746 (2501 B; + guard-scoped `alternate` 644 at +0x1c); `if (index == NONE && !((1 <<
// state) & 3)) goto done; else if (index == NONE)` 505 (2504 B); `s_type_06b94f::is_alternate()` member method across
// all 4 sites 626 (2510 B) and + `set_state(char)` 628 (2496 B). On the 495 base, multi-use `track_definition` locals
// probing register allocation: `alternate_end_sound` 638 (`trk=EBP, tdef=ESI`, al 278, mk 144; + `s_track_phase` 638;
// + split `field_c_4 = 0` + `(bool)` alt 681), `end_sound` 604 (`2525 B, trk=EBP, tdef=ESI`, al 235; + `alternate_end`
// 662; + `s_track_phase` + 4-call `flag_set_12a1b0` 643), `active_flags` without `end_flags` 662 (`fr 0x40`, same with
// `s_track_phase`; + `alternate_end` 613 at `fr 0x48`; keeping `end_flags` 629 at `fr 0x48`), loop-wide `fade_in`
// without `end_flags` 645 (`2485 B, fr 0x38, trk=EBP, tdef=EDI`, al 221, mk 151; + 4-call `flag_set_12a1b0` + `(bool)`
// alt 612 at `fr 0x34` / same with `s_track_phase`; keeping `end_flags` + 4-call 648 at `fr 0x3c, trk=EBP, tdef=EDI`;
// + `alternate_end` + 4-call 654 `tdef=EDI`; + `alternate_end` + `end_sound` + 4-call 640 `tdef=ESI`), start-arm-only
// `fade_in` without/with `end_flags` 593/617 (`2518 B, fr 0x3c`; + retail guard/clear/phase/4-call stack 656 at `fr
// 0x38`). Even removing 7+ references via `fade_in`+`alternate_end`+`end_sound` keeps `track_definition` in a
// callee-saved register (`ESI`/`EDI`/`EBP`) rather than spilling to `EDX`/`[esp+0x54]`. Body unchanged at 495.
// M3 lane 12 r245 (reduced-image screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080,
// 0x21bd00, 0x21be20 and 0x21b940, all MATCH each run; control 495 at 2504/2518 B, +0x4). The flags parameter has two
// uses (the alternate bit and the 0x10 restart test); retail leaves it in its stack home and gives EBX the constant 1
// (the combine flag, the result flag, the restarted state and the state shift), ours gives EBX the flags. Forms: the
// alternate bit as plain `flags & 1` 495, as `bool const` 495, through TEST_FIELD_BIT 495 (the 495s the same code); the
// restart test with the state compared first 672 (2487 B, +0x3); the restart bit through TEST_FIELD_BIT on the
// shifted flags 728 (2504 B). Body unchanged.
// M3 lane GC r52 (17 untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH and 0 caveats each run; control 495 at
// 2504/2518 B, +0x4, fr=0x3c, al=250, mk=127; body unchanged): on 495, per-arm `track_definition` pointers move
// `track` to retail's `EBP` even without the one-byte phase wrapper (669 at `2532 B`, `i * 0x58` in `EDI`), and
// combined with the one-byte phase wrapper + guard-scoped `alternate` hits 581 at exact `2518/2518 B`, `+0x1c`,
// `fr=0x3c`, `EBX=1`, `track=EBP`, `al=213, mk=125` (+ explicit 4-store clear + `(bool)` alt compares + no
// `end_flags` 677 at `2525 B, al=229, mk=115`); `short` clear loop 712 (`2518 B`); `TEST_FIELD_BIT` bit-0 impulse
// init 677 (`2489 B`, + phase/guard/clear/`(bool)` 689 at `2494 B, mk=119`); `track` declared before
// `track_definition` 615 (`2503 B, al=249`); inner-walk single sound-index read 654 (`2491 B, fr=0x38`); a plain
// inline per-track body helper outlines (2206 at `1054 B`), while `__forceinline` ties 495; a `__forceinline`
// combine-sources helper regresses to 822 (`2612 B`); nested `if (created)` inside init, a 2-caller max-distance
// inline helper (496), an inline state-reference lookup helper, chained state assignments, `for`-loop combine
// accumulation, and a 2-use `short sound_class` local all tie 495 (same code). Body unchanged at 495.
// M3 lane GB r117 (15 compiled untried fast trials with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050,
// 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats every run; control 495 at 2504/2518 B, +0x4, fr 0x3c,
// al 250, mk 127; body unchanged): on 495, 4-call existing flag_set_12a1b0 from byte bit 0 with late impulse_alternate
// 625 (2488 B) and with inline flag bit expressions 613 (2490 B, mk 123); + (bool) alt compares + no end_flags 630
// (2491 B, mk 113); splitting track_definition after calls by re-indexing definition->tracks[i] moves track to EBP and
// loop-top track_definition to EAX at 702 (2558 B, fr 0x3c); a 2-use inline state-reference pointer helper also moves
// track to EBP (track_definition ESI) at 619 (2520 B, fr 0x40); an inline transition-walk helper 686 (fr 0x40); naming
// current_sound in active / stop / both arms 670 / 617 / 664; 4-float struct zero copy for listener_gains 727 (2532 B);
// outer-loop track_definition declaration and nested if (state == 0) start_sound local both tie 495 (same code). On the
// 495 retail-shaped stack (1-byte field_c_4 wrapper + guard alternate + creation exit + late-alt 4-call + (bool) alt):
// 735 (fr 0x3c, +0x1c, EBX=1), + post-call track_definition split 793 (fr 0x40, track=EBP, tdef=EAX, EBX=1), + struct
// zero + current_sound locals 710 (fr 0x40, EBX=1). Body unchanged at 495.
// M3 lane 7 r290 (fast with the same ten companions, all MATCH each run; control 495 at 2504/2518 B, +0x4, aligned
// 269, masked 127). Our constant 1 is one candidate over the whole body (37 references, never coloured); retail's EBX
// piece of it starts inside the NONE guard. The alternate bit computed there (r295's 656, 2488 B) gives retail's entry
// with EBX = 1 (aligned 257, masked 114); the rows then shift by two because our listener-gain clear forms
// `lea eax, [ebp + 0xc4]` and stores through EAX (7 bytes shorter than retail's four direct `[ebp + ...]` stores of
// EAX = 0), which moves the track loop's head padding. On that base: the clear as four element stores 688 (2518 B,
// the zeros through XMM), as a counted loop 584 (2500 B), memset on the array's address 656, `created = true` ahead
// of the creation call 656; the four element stores alone 594 (2518 B). Body unchanged.
// M3 lane 2 r214 (fast screen with the same ten companions, MATCH each run; control 495 at 2504/2518 B, aligned
// exact/offset-masked/register-masked 217/189/80). Retail's listener-gain clear is `xor eax, eax` and four stores at
// [ebp + 0xc4..0xd0]; ours forms `lea eax, [ebp + 0xc4]` and stores through it, though both builds form the same
// address again (`lea ecx, [ebp + 0xc4]`) for the accumulation loop. Forms on 495: memset on the array's address 495
// (same code); the post-walk `continue` test with `(bool)` on its alternate compare alone 601 (2500 B, 214/185/76: that
// site becomes retail's `test; setne; cmp cl, al`, two bytes shorter, which shifts every later row); the crossfade
// test's compare alone 593 (2500 B, 217/189/77); the track as `&((...) sound->track_storage)[i]` 495 (same code); the
// normalisation scale as one conditional expression after the energy loop 701 (2488 B). Body unchanged.
// M3 lane 6 r308 (fast screen with the same ten companions, MATCH each run; control 495 at 2504/2518 B). Reading: in
// the whole retail image only five places zero four or more neighbouring dwords as `xor eax, eax` plus stores at
// `[reg + disp]` (this clear among them); the matched ones are explicit integer stores or an inlined constructor of an
// object array, while a 16-byte memset (ours) forms the address in a register. Diagnostics, not keepable: the gains as a
// four-real record assigned a value-initialised temporary 712 (2518 B, the address still formed); four integer zero
// stores through the gains' bits 710 (2501 B: the stores fold, the zero comes from a live EAX); that with the alternate
// bit computed inside the NONE guard 719 (2485 B). Forms: the impulse init from the flags' low byte (retail's `movzx`)
// alone 677 (2489 B); the four impulse bit updates through the existing dword flag helper alone 495 (same code: the
// pairs under one test still merge, where retail tests each bit's flag again). Body unchanged.
// M3 lane 5 r313 (fast screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00,
// 0x21be20 and 0x21b940, MATCH each run; control 495 at 2504/2518 B, aligned 217, masked 105). Allocator reading: the
// track definition ranks 120 (its loop-top block alone +160) and takes EBP, the last free callee-saved register; the
// track pointer ranks 100 (31 references, but live and unread through 76 blocks against the definition's 64) and is cut
// into pieces. Retail's impulse block tests each bit twice (`and al, 1; je`, then `test al, al; je` on the same bool)
// and computes the second bit after the first pair; ours merges each pair under one test. Forms: the four impulse tests
// on the flags expression with no bools 625 (2507 B: the pairs then test separately, but the flags are read again
// after each join); the second bit's bool declared after the first pair 636 (2507 B, the pairs still merge); that with
// each pair's second test on the expression 675; the second tests alone on the expression 669 (2536 B); the four
// updates as conditional expressions 495 (same code); a `short` loop counter 640 (2511 B); the track definition read
// as `definition->tracks[i]` at each use 773 (2617 B); the track read through the storage at each use 730 (2633 B);
// both 893 (2748 B). Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, MATCH unless noted;
// control 495 at 2504/2518 B, aligned 269). Forms: the alternate flag as `(bool)(flags & 1)` 495; as `flags & 1 ? true
// : false` 495 (both the same code); the two gates as one `definition_index != NONE && looping_sound_system_available()`
// test 768 (2510 B; 0x18a7b0 27, 0x21d630 120); the definition pointer formed ahead of the availability test 509;
// `created` declared at the top beside `result` 567. Body unchanged.
// M3 lane 5 r315 (reduced-image screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080,
// 0x21bd00, 0x21be20 and 0x21b940, MATCH each run; control 495 at 2504/2518 B, aligned 269, masked 127). Forms: the
// start arm's fade-in duration read once at the top of the faded branch and passed to the fade-in call as well 617
// (exactly 2518 B, aligned 273, masked 133); that with `(bool)` on the two post-walk alternate compares 606 (2508 B,
// masked 123; every opcode count then within two of retail's); the two `(bool)` compares alone 628 (2496 B, masked
// 119); those with the listener-gain clear as a counted loop of zero stores 715 (2508 B); the duration form with the
// counted clear 706 (2518 B); the duration and `(bool)` forms with the alternate bit computed inside the NONE guard 659
// (2492 B, aligned 252, masked 110, retail's EBX = 1), plus four element zero stores 686 (2508 B), the four stores
// without the guard form 725. Body unchanged.
// M3 lane 13 r222 (reduced-image screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, MATCH each run;
// control 495 at 2504/2518 B, aligned 269). Forms: the sound_class parameter typed `short` (definition and both
// declarations; its two uses already narrow it) 495 (same code); `created = true` ahead of the creation call on main's
// body 494 (aligned 269: the flag store moves ahead of the pushes, not retail's compare-first order; one point, not
// kept); the listener-gain clear as four integer zero stores through the elements' bits (diagnostic) 710 (2501 B);
// `result` declared ahead of `alternate` 495 (same code); no `alternate` local, `(flags & 1) != 0` written at its two
// uses 762 (2505 B, aligned 386). Body unchanged.
// M3 lane 11 r232 (reduced-image screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, MATCH each run;
// control 495 at 2504/2518 B). On lane 6 r274's lead (the sound_class store after the source copy, re-measured 488) the
// parameter homes are retail's, but the track definition still wins EBP (120 against the track's pieces) and the track
// is the object spilled to sound_flags' home, where retail spills the definition there and keeps the track in EBP.
// Forms: the track pointer and seed computed after the track-alternate test 601 (2535 B), on the lead 596; on the lead,
// the start arm's phase zero stored at the end of each arm with next_state copied after the arms 663 (2500 B: each arm
// keeps its own store, no merged store and reload), `alternate` inside the definition guard 654 (2488 B, aligned rows
// 697 of 767), that with the short-counted gain clear and the creation arm's `if (index == NONE) result = false;`
// (r104's lead) 585 (2500 B, aligned 700). Body unchanged.
// M3 lane 13 r226 (reduced-image screen with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, MATCH each run;
// control 495 at 2504/2518 B). Forms: the last two flag bits passed as `(flags & 2) != 0` and `(flags & 4) != 0` 495;
// the gain total declared ahead of the scale 496; both gain loops as `for` loops over the one index 495; the resume
// test nested (`if (flags & 0x10) { if (state == 0) ... }`) 495; the shared-source test with `!= 0` on the
// definition bit 495 (each the same code). Body unchanged.
// M3 lane 6 r315 (reduced-image screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080,
// 0x21bd00, 0x21be20 and 0x21b940, MATCH each run; control 495 at 2504/2518 B, brackets = [aligned, registers and slots
// masked], control [269, 127]). The track definition walked as a pointer from the block's first element (stepped in the
// loop's increment) gives retail's register roles for the whole loop: the track takes EBP, the definition stays in its
// stack home and is reloaded into EDX, and the first alternate test becomes retail's `mov eax, [edx + 0x44]; or esi, -1;
// cmp eax, esi`: 639 (2535 B) [206, 108]. Retail forms the element from the index in each pass (`imul edx, edx, 0x58`),
// so the walk is a lead, not retail's form: what it changes is the 160 points the loop-top block gives the definition
// when its address is formed in place (definition 120 against the track's 100 on main). On the walk: `alternate` inside
// the definition guard 567 (2519 B, first +0x1c) [194, 95]; `(bool)` on the two post-walk alternate compares 593 (2527 B)
// [196, 98]; both 580 (2511 B) [184, 85]. Other forms: the element as `definition->tracks + i` 495 (same code); the
// transition test through 0x21a050 re-measured 666 (2484 B, called, as listed). Body unchanged.
// M3 lane 6 r316 (fast screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80; control 495). Forms: the
// walk's next state through one transition-table pointer chosen once by the track's alternate flag 658 (2496 B); the
// listener-gain clear as one chained assignment of 0.0f to the four elements 594 (2518 B, zeros through XMM); the
// creation block clearing the sound index itself, with the reset under the sound-index test alone 495 (2504 B, a tie);
// both 594; that creation form with `alternate` computed inside the definition guard 656 (2488 B, first +0x1c).
// Allocator reading on main: the track definition (120) takes EBP; the track itself is cut into pieces of 156, 132 and
// 116. Body unchanged.
// M3 lane 5 r322 (fast screens; control 495 at 2504/2518 B). Allocator reading on main: the track definition ranks
// 120 (the loop-top block alone +160) and takes EBP; the track ranks 100 (+600 where referenced, -500 over 76 live but
// unreferenced blocks, the start arm's find and fade blocks among them). `alternate` inside the definition guard
// re-measured 656 (2488 B, first +0x1c, the entry retail's up to the creation call). Forms: the track pointer stepped
// in the loop's increment with the definition still indexed 606 (2518 B: the definition keeps EBP and the track goes to
// memory); that with `alternate` inside the guard 584 (2497 B); the start arm's faded branch first (`if (flags & 1)`)
// 506 (2503 B); the old-end fade's duration read at its conversion (no `duration` local) 543 (2500 B); the sound tables
// global read at each use (no `tables` local) 495 (same code). Body unchanged.
// M3 lane GB r120 (22 untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at 2504/2518 B,
// +0x4, frame 0x3c, 767/767 insns, aligned 287, masked 151; body unchanged): four element-sized `memset` clears on
// `listener_gains` 710 (2501 B: emits retail's four direct `[ebp + 0xc4..0xd0]` integer zero stores without `lea`,
// reusing a zero `eax`); early returns at `definition_index == NONE` alone 798 (2485 B, +0x3) and across all exits
// 802 (2459 B, +0x3, confirming single exit); a single reused impulse flag bool (plain ifs or existing
// `flag_set_12a1b0`) 636/636 (2507 B); a local bit-set/test flags struct for `impulse_states` 669 (2495 B); an inline
// helper for the track's next-state sound lookup 658 (2491 B); `track_alternate` as one `&&` expression 616 (2518 B);
// `else replacement = NONE` without `end_flags` 635 (2518 B); inlined `start_with_fade` 646 (2503 B); full
// early-return + flags-struct + `(bool)` alternate + four-`memset` stack 800 (2458 B); hoisted `stored_source` from
// after the source copy through the tail 497 (same with `class_pitch` and merged stop fade guard 497); dropping
// `stored_source` at the tail 496; nested tail release `if` 594; `class_pitch` computed ahead of `bounds` (either add
// order), merged stop fade guard without `continue`, `scale * gain * gains[gain_index]`, `if/else`
// `lookup_identifier`, inlined `current_alternate` before the walk, and `sound_index == NONE` first in the active arm
// all tie 495 (same code). Body unchanged.
// M3 lane 13 r231 (fast screens with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070 and 0x21cf80, MATCH each run; control
// 495 at 2504/2518 B, aligned 269). Allocator reading on main: the track definition ranks 120 and the track 100 (the
// loop-top block alone gives the definition +160 and the track +32), so a change of about 20 in either decides who
// holds EBP. Forms: the pitch arm's two track stores in the other order 495 (same code); the impulse states built in a
// `byte` 677 (2484 B); the fade-out arm's sound index read into a local once 495 (same code); that with `alternate`
// inside the definition guard 656 (2488 B, first +0x1c, aligned 257); the combine block's distance, position and gains
// declared together at its top 495 (same code). Re-measured: `alternate` inside the definition guard alone 656;
// `created = true` ahead of the creation call 494. Body unchanged.
// M3 lane GC r62 (26 untried compiled fast trials across 3 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at 2504/2518 B,
// +0x4, frame 0x3c, al=250, mk=127; body unchanged): byte-stride `(byte *)tracks + i * sizeof(...)`, an inline
// element-lookup helper, and a track reference alias all tie 495 (same code); a 4-iteration element-sized `memset`
// loop on `listener_gains` 712 (2518 B: emits retail's exact `xor reg, reg; mov [ebp+0xc4..0xd0], reg` without `lea`
// or `xorps`); a local bit-flags struct for `impulse_states` with inline shift-test methods 626 (2507 B: emits
// retail's exact `movzx` + 4 unmerged `or`/`and` pairs with CSE'd `al`/`cl` and no `[reg+4]` reload); a 1-byte
// phase-value struct member for `field_c_4`/`next_state` inside `s_type_06b94f` alone 656 (2502 B, al=221, mk=119:
// flips `track` into retail's EBP without per-arm pointers, all 10 peers MATCH; + element `memset` loop + bit-flags
// struct 693 at 2519 B, mk=114); a template tag-block view (outlines under /Ob1) 674 (2547 B, trk=EBP, al=230, mk=121;
// + guard-scoped `alternate` 669 at 2531 B, +0x1c, al=218, mk=108; + full stack 631 at 2522 B, mk=87); a 4-float
// static-array `set_all` (outlines 715 at 2518 B; `__forceinline` emits `xorps` 742); guard-scoped `alternate` + byte
// offset local 656 (2488 B, +0x1c); combining guard-scoped `alternate`, element `memset` loop, local bit-flags struct,
// and `(bool)` post-walk alternate compares 744 (2483 B, fr=0x38, mk=103; + cast phase struct 744; + `.test(next)` 744;
// + `track` first 742 at mk=99; + `sound_class` after copy 751; + 4-call `flag_set_12a1b0` on a dword local 721 at
// +0x1c, mk=101); combining those with the 1-byte phase-value member in `s_type_06b94f` 717 (2495 B, +0x1c, fr=0x3c,
// trk=EBP, mk=96; + per-arm `track_definition` 702 at 2508 B, al=233, mk=91; + scalar init phase 743 at fr=0x38;
// + start-arm `fade_in` local 719; + stop-arm `track_definition` 719 at mk=97; + `track` first 739 at 2475 B, +0x1c,
// al=236, mk=89: places BOTH `track` in EBP and `state` in EBX simultaneously, leaving only `track_definition` in ESI
// instead of spilled to `[esp+0x54]`). Body unchanged at 495.
// M3 lane GD r67 (32 untried compiled fast trials + 3 repros across 4 batches with 0x18a7b0, 0x21d630, 0x21aeb0,
// 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at
// 2504/2518 B, +0x4, frame 0x3c; body unchanged). On HEAD (495): `seed` as a ternary flips `track` into retail's EBP
// without a phase wrapper (552 at 2499 B, frame 0x3c, `track_definition` in EDI; with nested creation guard 765);
// eliminating the `track_definition` local (`definition->tracks[i]` everywhere) gives 773 (2617 B, `track` in EBP,
// with typed `tracks[3]` array 773, with inline `current_alternate` 779); a file-local track-alternate predicate 616
// (2518 B); nested creation guard inside `else` (no outer `index != NONE` re-test) 746 (2501 B); a file-local inline
// old-end fade helper outlines under `/Ob1` (792 at 2391 B, frame 0x38); typed `tracks[3]` member in `s_type_5ef569`,
// `distance` declared before `maximum`, `const` `track_definition`, and file-local inline helpers for next-sound
// lookup, maximum distance, update phase and listener address all tie 495 (same code). On the held 1-byte phase +
// guard-scoped `alternate` + element `memset` loop + local bit-flags struct + `(bool)` alternate-compare stack
// (re-measured 717 def-first / 739 track-first at frame 0x3c, +0x1c, prologue lines 1-68 exact, `track` in EBP,
// `track_definition` in ESI): `seed` ternary 715 def-first / 739 track-first; nested creation guard 717 (2523 B, with
// `seed` ternary 717); eliminating `track_definition` 825 (2611 B, with inline `current_alternate` or typed `tracks[3]`
// 825), re-indexing only after the walk 704 (2518 B, spills `track_definition`) or only in the stop arm 743 (2482 B);
// inline `current_alternate`, member flag-test helper, named start-sound local, `distance` before `maximum` and inline
// max-distance helper tie 717/739; walk-loop cached sound-definition local 773 (2452 B, frame 0x38); file-local
// old-end fade helper outlines (839 at 2388 B). Body unchanged at 495.
// M3 lane 3 r384 (H2M_FAST with 0x21aeb0, 0x21b070, 0x21cf80, 0x21b940, 0x21bd00 and 0x21be20, all MATCH each run;
// control 495 at 2504 B). Allocator reading: the flags byte (four reads) takes EBX on main; retail's EBX is the constant
// 1. Re-measured: `alternate` declared inside the definition guard 656 (2488 B; the entry is then retail's to +0x68, EBX
// = 1, and the energy loop loses its jump over the padding). Forms: the lookup-miss arm's `goto done` as `return
// result;` 498 (2518 B, retail's length; lead, the count rises); that with `alternate` inside the guard 649 (2500 B);
// `maximum` set by if / else in place of the ternary 495; `minimum` so 495; the position declared ahead of the gain
// 495 (the 495s the same code). Body unchanged.
// M3 lane GC r68 (23 untried compiled fast trials + 2 refs across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0,
// 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH, 0 caveats; control 495 at
// 2504/2518 B, +0x4, frame 0x3c; body unchanged): on clean HEAD (9), dropping `end_flags` hits retail's 2518 B (590,
// `td=EBP`); `seed` via `if/else` flips `track` into EBP (552 at 2499 B, `td=EDI`; with no `end_flags` 608 at 2504 B,
// `td=EBP`); a 4-float array wrapper with element `memset` clear on both `gains` and `listener_gains` 712 (2518 B);
// hoisting `stored_source` ahead of `function_21d060` across combine and tail 497; a track-block union, a track-block
// pointer, inline `(gains[i] * gain) * (gains[i] * gain)`, and nested `if (state == 0)` start guard all tie 495 (same
// code). On the phase-wrapper + guard-scoped `alternate` + element-`memset` + bit-flags-struct + `(bool)` alt stack
// (14 untried; refs 743 merged / 735 unmerged shift-test at frame 0x40, `trk=EBP, td=ESI`): dropping `end_flags`
// restores frame 0x3c (`+0x1c`) and flips `track_definition` back above `track` into EBP (721/734 merged, 722/732
// unmerged, confirming +/-2 stop-arm refs decide the `track`/`track_definition` boundary); `track_definition` after
// `seed` and `seed` via `if/else` both 738; nested `start_sound_index` local, active arm without early `continue`s,
// typed tag-reference struct in the walk, track-block pointer/union, track-alternate predicate, and inline next-sound
// method all tie their base (735 / 721 / 734). Body unchanged at 495.
// M3 lane GA r134 (19 untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at
// 2504/2518 B, +0x4, frame 0x3c, aligned 250, masked 127; body unchanged): on main (7 trials): `for` energy loops and
// named `fade_ms` in the old-end fade both tie 495 (same code); replacing `goto done` with `return result` 498
// (2518 B); dropping the old-end `duration` local 543 (2500 B, frame 0x38); early returns after both `function_21b070`
// calls 556 (2519 B); inline `(bool)` at all three active-arm alternate compares dropping `current_alternate` 628
// (2496 B, aligned 242, masked 119); `if/else` `combine_sources` 670 (2487 B, aligned 247, masked 123). On the held
// 1-byte phase-wrapper + guard-scoped `alternate` + element-`memset` + local bit-flags-struct + `(bool)` alternate
// stack with `if/else` `combine_sources` (12 trials): plain-`inline` bit-flags methods outline under `/Ob1` (727..833,
// frame 0x44..0x48 across `for` energy loops, no `goto`, `track` before `track_definition`, cached track flags, and
// early `function_21b070` returns); with `__forceinline` bit-flags methods 717 (2495 B, +0x1c, frame 0x3c, `track` in
// EBP, `track_definition` in ESI, aligned 253, masked 96; same 717 with inline `(bool)` at all three active compares),
// dropping `end_flags` 737 (2489 B, frame 0x38, `track_definition` in EBP), and re-indexing the track definition inside
// the active arm drops masked diffs to 78 (719 at 2484 B, +0x1c, frame 0x3c, `track` in EBP, aligned 217) with active
// walk, crossfade and playback matching retail structurally once `track_definition` leaves its callee-saved register.
// Body unchanged at 495.
// M3 lane GA r136 (145 compiled untried fast trials across 11 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at
// 2504/2518 B, +0x4, frame 0x3c, aligned 270, masked 128; body unchanged): on main, a 4-float array wrapper with a
// reference-taken fill emits retail's four zero stores without `xorps` (712 at 2518 B); an inline tag-block element
// getter, a 2-byte sound-class view, a seed-pointer getter, and flipping the creation `else if` tie 495; `if (0 <
// definition->track_count)` 496; hoisted `stored_source` + inline square + fill wrapper 497; clean creation guards
// without the repeated test (`bool valid`, `if (result)`, `result = index != NONE`, `else return result` without
// `else result = false`) 739..761 (2485..2518 B, all sink creation cold) and `do/while(0)` 839; plain `dword
// impulse_states` with 5 plain `if`s 609..675; caching `alternate_end_sound_index` 496 (+ `impulse_flags` 496; +
// `fade_in_duration` 629 at frame 0x3c flipping `track` into EBP, aligned 235; + `start_sound_index` 629; without
// `end_flags` 615 at 2518 B); `previous` before `next` 631; named walk sound-index local 654. On the held match-only
// stack (1-byte phase wrapper + guard-scoped `alternate` + repeated creation `index == NONE` test + short gains clear
// loop + no `end_flags`; held as a patch, NOT kept because guard-scoped `alternate`, repeated creation test, clear
// loop, `track`-first declaration order and ternary `seed` are match-only): plain `dword impulse_states` from
// `(bool)(track_definition->flags & 1)` + 4 plain `if`s hits 433 (2504/2518 B, +0x1c, frame 0x3c, 767 insns, first 224
// insns and closing epilogues verbatim; + ternary `seed` + `start_sound_index` 470 at frame 0x40; on main without the
// match-only pieces 596..692); 5 plain `if`s from 0 emits retail's exact 29 impulse instructions (558..609; + ternary
// `seed` 485 at 2518 B, `sound` at 0x20, aligned 215, masked 73); adding `impulse_flags` + `track` first + inline
// `(bool)` alternate compares + `previous` first with plain `if` `seed` hits 567 (2497 B, +0x1c, frame 0x3c, `sound`
// at 0x20, `state` in EBX, `track` in EBP, `track_definition` in EDI, `impulse_states` in ESI, aligned 176, masked 63;
// + `alternate_end_sound_index` local drops `track_definition` below `impulse_states` into ESI at 555 with 3 of 4
// exact retail callee-saved registers, `track` in EBP, `state` in EBX, `impulse_states` in EDI; + `fade_in_duration` +
// `start_sound_index` + hoisted `track_flags` 546, still leaving `track_definition` in ESI); `bit_vector_set`/test
// 693..726 (spills `impulse_states`); calling `function_126df0` for old-end fade 797 (2437 B, does not inline under
// `/Ob1`); `do/while` walk 616, `for` walk / bitfield flags / `const` pointer / split offset / split `0x14` mask tie;
// clean creation guards on the stack (`valid`, `if (result)`, `eqfirst`, `bool_and`, `result = index != NONE`, `else
// return result`) 682..751; diagnostic probes removing `track_definition`'s single depth-2 walk reference (`al=132`,
// `mk=58`, `track_definition` spilled to `[esp+0x54]`/`EDX`) or pointer-walking `++track_definition` (`mk=57`) confirm
// start, impulse, walk, crossfade, playback, pitch and stop match structurally once `track_definition` loses its
// fourth callee-saved slot. Body unchanged at 495.
// M3 lane GB r138 (14 untried compiled fast trials with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050,
// 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at 2504/2518 B, +0x4, fr=0x3c;
// body unchanged): on HEAD, `tracks_block` pointer (`count`/`elements` struct view), nested `if (offset != NONE)` in
// the walk, and that with flipped `impulse_states` branch all tie 495 (same code); existing `real_truncate` on old-end
// fade 637 (`2518 B, fr=0x40`); single `if/else` setting both `combine_sources` and `lookup_identifier` 670 (`2487 B`);
// `if (index == NONE)` outer creation guard with `result = index != NONE` and no `goto done` 773 (`2485 B`); `if (index
// != NONE || ((1 << state) & 3))` creation guard without `goto done` 682 (`2520 B`; + guard-scoped `alternate` 669 at
// `2504 B, +0x1c`); file-local force-inline pitch helper (`class_pitch` first) 602 (`2508 B`); nested stop fade guard
// `if (impulse_end || end_definition == NONE)` without `end_flags` 590 (`2518 B`); `if`-assigned stop fade duration 592
// (`2518 B`); `dword` `impulse_start`/`impulse_alternate` 613 (`2518 B`); `gains[gain_index] * (scale * gain)` 544
// (`2500 B`); combined `tracks_block` + `if/else` combine + nested walk `offset` + nested stop guard 628 (`2499 B`).
// Body unchanged at 495.
// M3 lane GB r140 (15 valid untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr=0x3c; body unchanged): on HEAD, caching `track_count = definition->track_count` 639 (`2518 B,
// fr=0x40`), hoisting `tracks = definition->tracks` 624 (`2518 B, fr=0x40`), old-end `fade_curve = 1` after
// `fade_start_time` 496 (`2504 B`), pitch add order `((upper - lower) * gain + lower) + class_pitch` 495 (same code),
// existing `s_looping_sound_system::source_update_phase` bitfield 712 (`2518 B`), raw byte-shift `source` flag tests
// 764 (`2483 B`), `byte *track_def_bytes` alias before the walk 495 (copy-propagated, same code), clean `no end_flags`
// + `(bool)(track_definition->flags & 1)` + 4 plain `if`s 626 (`2499 B, fr=0x3c`); re-indexing `&definition->tracks[i]`
// only inside the depth-2 `while` walk flips `track` into `EBP` and spills `track_definition` on clean HEAD at 507
// (`2524 B, +0x2, fr=0x40` from CSE'd `i * 0x58` spill; + no `end_flags` 561, + ternary `seed` 662). On the held
// match-only stack (1-byte phase member + guard-scoped `alternate` + repeated creation test + short clear loop + no
// `end_flags`): 5-if stack + `track_def_bytes` 598 (`fr=0x40`, + hoisted `tracks` 610), + walk-only re-index 624
// (`fr=0x44`, `track=EBP`, `track_definition` spilled), and 4-if `(bool)` stack + walk-only re-index 560 (`2525 B,
// fr=0x44`). Body unchanged at 495.
// M3 lane 16 r270 (fast screen; control 495 at 2504/2518 B). Allocator reading on main: the track definition ranks 120
// (+560 referenced, -440 live only; +160 of it from the copy, multiply and add of the scaled index at the loop top)
// against the track pointer's 100 (+600, -500). Forms: the track reset written in both arms (`if (created) {...}
// else if (track->sound_index == NONE) {...}`) 664 (2501 B); the old-end fade's duration read at its store (no
// local) 543 (2500 B); the start-fade bool and the playback fade test reading the start bit from `impulse_states`
// (the track then outranks the definition, 100 against 94, and takes EBP, but the definition takes EDI instead of a
// stack home) 690 (2541 B); the start-fade bool alone 652; the two with `end_flags` dropped 657 (2521 B). Body
// unchanged.
// M3 lane GD r82 (21 compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80,
// 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH throughout, 0 caveats; control 495 at 2504/2518 B,
// +0x4, frame 0x3c, 767/767 insns, aligned 458, masked 127; body unchanged): flat `if (state == 0 && (flags & 1))` /
// `else if (state != 0)` playback fade, explicit `next_state` ternary stores without reading `field_c_4` back, and
// `long const *` walk reference all tie 495 (same code); dropping both `tables` and `bounds` locals in pitch ties 495
// (aligned 461, masked 129); swapping `if (track_definition->flags & 1)` start-fade arms 506 (2503 B); four direct
// `0.0f` stores clearing `listener_gains` 594 (exact 2518/2518 B, `xorps` stores); short-circuit `track_alternate =
// alternate && (...)` 616 (2518 B); `bool current_alternate` in stop arm 631 (2518 B); `short i` loop counter 640
// (2511 B, `track=ESI`, `track_definition=EBP`); hoisted transition-table pointer across walk 658 (2496 B);
// standalone `(bool)(track_definition->flags & 1)` impulse init 677 (2489 B, `track=ESI`, `track_definition=EBP`);
// walk without `reference != NULL` check 678 (2479 B, `track=ESI`, `track_definition=EBP`); `long c` `0.0f` clear
// loop 712 (2518 B); early `if (index == NONE) return false;` 753 (2485 B); all early returns dropping `goto done`
// 761 (2502 B); re-measured typed raw tracks, chained state, `const` track definition, nested `state == 0` (495 each),
// no `stored_source` (496), and 4-call `byte_flags_set` impulse (677). Body unchanged at 495.
// M3 lane GD r85 (22 untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH every run, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr=0x3c, trk=edx, td=ebp, al=458, mk=127; body unchanged): hoisting `tracks` pointer before
// the loop, `word_flags_set` clearing bit 1 on `sound->sound_class`, dropping `tail` local in `combine_sources`,
// named pitch `lower`/`upper`/`class_pitch` locals, references for `track_definition` and `track`, byte-offset
// arithmetic for `track` or `track_definition`, and an `impulse_flags` local alone all tie 495 (same code);
// standalone `start_sound_index` local and stop arm without `end_flags` with `if/else` duration 590 each (`2518 B,
// fr=0x3c, trk=ecx, td=ebp`); standalone `fade_in_duration` local 617 (`2518 B, fr=0x3c`); `__forceinline` alternate-
// state and state-setting methods on `s_type_06b94f` (alone or with `impulse_flags`) 628 (`2496 B, fr=0x3c, al=451,
// mk=119`); 3-`if` combined-mask impulse flags (`1`/`0x44`/`0x28`) 667 (`2458 B, trk=esi, td=ebp`); a 2-site
// `__forceinline` maximum-distance helper 746 (`2518 B`); early `return true` on `definition_index == NONE` 798
// (`2485 B`). Hoisting `track_flags` at the loop top (dropping `end_flags`) flips `track` into `ebp` and spills
// `track_definition` to `edx` without touching the walk (`dword` 686 at `2545 B, fr=0x48`; `byte` 690 at `2542 B,
// fr=0x44, mk=125`; active-arm-only `dword` 629 at `2518 B, fr=0x48, td=edi` and `byte` 664 at `2510 B, fr=0x44,
// td=edi`; + `start_sound_index` + `fade_in_duration` 692, + early `return true` 772). Body unchanged at 495.
// M3 lane GA r147 (15 untried compiled fast trials with all 10 matched peers 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 MATCH throughout, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr=0x3c, trk=edx, td=ebp, al=458, mk=127; body unchanged): `s_tag_instance *instances = g_4e3b44`
// at top 682 (`2509 B, fr=0x40`) and in playback only 495 (same code); existing `sound_definition_get` +
// `sound_class_definition_get` in playback pitch 612 (`2511 B`); `stored_source` scoped only to `function_21d060` +
// `combine_sources` 498 (`2504 B`); track-first default `seed` (`&track->field_8_4`, overridden when `!(flags & 0x30)`)
// 532 (`2499 B, fr=0x3c, trk=ebp, td=edi, al=392, mk=116`); hoisted `sound_tracks` pointer, stop-arm inline fade-out
// duration, `short track_index = (short)i`, and existing `SOUND_PLAYBACK_GET` at all three `track_sound_get` sites all
// tie 495 (same code); splitting `!(track_definition->flags & 0x14)` on HEAD 590 (`2518 B`); hoisted `listener_gains`
// pointer in `combine_sources` 723 (`2485 B`); reusing `current_alternate` at all three active-arm tests 701 (`2477 B,
// fr=0x40`; without `end_flags` 698 at `2480 B`); hoisting `system` pointer from availability check through
// `update_phase` 751 (`2503 B`); default-first stop arm without `end_flags` 675 (`2483 B`). Body unchanged at 495.
// M3 lane GD r90 (17 compiled untried fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH every run, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr=0x3c, 767/767 insns, al=455, mk=181): short sound_flags (with callers updated), reading
// class_pitch into a real local before bounds, and `scale * gain * gains[gain_index]` with a 2-long tag-reference
// walk struct all tie 495 (same code); word flags 499; byte flags (with or without short sound_flags) 553 (2496 B);
// value-returning 4-call bit-setting helper on impulse_states 609 (2504 B, fr=0x3c, mk=168); 5-call pointer or
// value-returning bit-setting helper 626 each (2507 B, +0x2, mk=174); existing looping_track_get 699 (2521 B);
// existing looping_sound_track_has_next_sound 666 (2484 B, stays out of line); flat else-nested creation with
// `goto done` 746 (2501 B) or early returns 737 (2501 B); flat creation + guard-scoped alternate + 5-call bit-setting
// helper + `(bool)` alternate compares 715 (2499 B); structured `if (impulse_end || end_definition == NONE)` stop arm
// 617 (2488 B; without end_flags 634 at 2495 B). Body unchanged at 495.
// M3 lane GA r151 (13 untried compiled fast trials with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050,
// 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH unless noted, 0 caveats; control 495 at 2504/2518 B, +0x4,
// fr=0x3c; body unchanged): existing `normalize3d` 494 (`2504 B`, -1 under keep bar); existing `local_camera_get`,
// lower-first and class+lower-first pitch add orders, and flat `if/else if` stop-end dispatch all tie 495 (same
// code); integer pitch subtraction before float cast 496 (`2502 B`); existing `playing->looping = 1` and
// `SOUND_PLAYBACK_GET` `playing->fading = 1` bitfields 498 each (`2504 B`); `dword current_alternate` in active arm
// 618 (`2518 B`); `for`-loop transition walk 631 (`2506 B`); default-first stop arm keeping `end_flags` 675 (`2483 B`);
// `if (minimum < 0.001f)` 723 (`2488 B`); default-false `combine_sources`/`lookup_identifier` 779 (`2487 B`, breaks 2
// peers). Body unchanged at 495.
// M3 lane 16 r273 (about 85 fast trials, the matched peers in the same file MATCH unless noted; control 495 at 2504 B,
// 269 rows differing once lined up, 129 with registers and stack offsets masked): retail keeps the track in EBP, the
// state in EBX, the definition in no saved register (a frame home) and NONE in ESI at the loop top. Forms, score
// (bytes, aligned / masked): `alternate` read inside the definition guard 656 (2488 B, 257 / 116); with one shared
// predicate helper for the two stop tests 690 (250 / 108); with the state held as a byte 692 (234 / 101); with no
// end-flags local 683 (2481 B, 290 / 98); with a tail distance helper, a walk reference helper, a next-state helper
// and the playback state copied once 676 (2497 B, 305 / 108); the impulse bits spelled as a mask, a shift or a field
// 668 to 683; the gains cleared by a loop 717 (328 / 105); the track reset in both arms 741 (2488 B); the creation
// guards nested, inverted or joined 717 to 735; the current state cleared in each start arm 743 (2484 B: the track
// takes EBP but the definition then takes ESI and the frame grows to 0x40); current and next state set in each arm
// 711 (2521 B); a next-sound helper 716. Two guard spellings, two helper spellings and a state alias give the same
// code. Body unchanged at 495.
// AC773. The track definition keeps EBP. Successful allocation as creation status 717, guarded 708,
// new handle for both resets 620. Either success 769, guarded 759 (source in EDX, late allocation),
// original handle or successful allocation 756, select between handles 770. Copy decision 721,
// guarded 552 (retail distance slots), preservation bit 716, guarded 700.
// Fresh mode after the walk 657, mode change 647, next definition present 631, shared mode gate
// 612, replacement-only gate 723, permission first 676. Separate alternate impulse bit or phase
// and bit together, each with saved flags or direct reads, 600. Ending present 672, sustained 628.
// M3 lane GC r97 (22 untried compiled fast trials across 2 batches with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070,
// 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH every run, 0 caveats; control 495 at
// 2504/2518 B, +0x4, fr=0x3c; body unchanged): on HEAD, shared `replacement` across crossfade and playback, a
// file-local inline next-sound-index getter, a 2-long tag-reference struct in the walk, a file-local inline block-
// element indexing helper, unsigned `i * sizeof(...)` track-definition indexing, a separate byte-offset local with
// subscripted track indexing, a file-local inline seed getter, and separate `for` loops in the energy pass all tie 495
// (same code); separate `for` loops with `normalize3d` 494 (2504 B, -1 from `normalize3d`, under keep bar);
// re-indexing the stop arm alone spills `track_definition` to a stack home and puts `track` in EBP (`fr=0x3c`) at 573
// (2530 B, matching start-arm and playback registers while shifting `sound` into EBX; + post-walk active re-index 722
// at `fr=0x40`; start-arm re-index alone 661); seed ternary with a local bit-flag record for `impulse_states` 603 (2520 B,
// `fr=0x40`, `track` EBP / `track_definition` EDI; without `end_flags` 609 at `fr=0x3c`; + track-first with inline
// alternate/state helpers 646; + guard-scoped `alternate` and shared `replacement` 675 at `+0x1c`), with shared
// `replacement` and no `end_flags` 608, or with a file-local inline track-alternate predicate 658 (2526 B, `fr=0x3c`,
// `track` EBP and `track_definition` spilled across start, crossfade and playback); track-first with the block-element
// helper 615 (2503 B); inline flag-test method on `looping_sound_track_definition` 616 (2507 B); retail-ordered
// `impulse_states` through a file-local inline dword bit-setting helper puts `impulse_states` in EDI at `fr=0x3c` with
// `track_definition` still EBP at 629 (2507 B; + guard-scoped `alternate`, no `end_flags` and inline alternate test
// 679 at 2494 B, `+0x1c`). Body unchanged at 495.
// M3 lane GD r101 (28 compiled fast trials across 3 batches, 22 untried + 1 compiler-setting diagnostic, with 0x18a7b0,
// 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH and 0 caveats
// every run; control 495 at 2504/2518 B, +0x4, fr=0x3c; body unchanged): on main, a 1-byte phase member wrapper with
// `void` assignment ties 495 (constant-forwards like `char`), isolating the reference-returning assignment (656 at
// 2502 B, `fr=0x3c`, `track` in EBP, `track_definition` in ESI) as the cause of the start-arm `field_c_4` reload and
// `track` promotion; a 32-bit flag wrapper member on `looping_sound_track_definition::flags` (either `__forceinline` or
// plain `inline`) 686 (`2541 B, fr=0x38`); a 2-byte `sound_class` wrapper member and a 3-element track-storage array
// wrapper each tie 495 (same code); interleaving `next_definition` and `local_2e47c8` NONE initialisers between the
// bit-0 `impulse_states` test and the remaining four plain `if` tests (plain or through a local bit-flags record) 626
// (`2507 B, fr=0x38`, emitting all 29 impulse instructions verbatim with `impulse_states` in EDI and `-1` in ESI; +
// `(bool)` post-walk alternate compares 672; + ternary `seed` 673); five plain `if` tests ahead of both NONE locals
// 670 (`2497 B, fr=0x40, track=EBP, track_definition=ESI`). Combining the reference-returning 1-byte phase wrapper with
// the interleaved impulse block: without `end_flags` 618 (`2507 B, fr=0x38`; + 4-float fill array + guard-scoped
// `alternate` 738 at `mk=112`; + `track` and `previous` first 741 at `mk=102`); keeping `end_flags` holds `fr=0x3c` and
// `track` in EBP at 616 (`2519/2518 B`; + 4-float fill array + guard-scoped `alternate` + `(bool)` alternate compares +
// `else replacement = NONE` 716 at `+0x1c, mk=99`; + `track` and `previous` first 738 at `mk=92`, + cached
// `alternate_end_sound_index` and `fade_in_duration` 721; + ternary `seed` 677 at `2500 B, +0x1c, mk=88`, moving
// `track_definition` to EDI while still not spilling to `[esp+0x54]`). Clean 5-`if` late-NONE + phase + fill-array +
// nested-creation stacks 752 / 706 (guard `alternate`) / 712 (cached `impulse_flags`, `fr=0x40, track=EBP`). Diagnostic
// (not kept): `#pragma auto_inline(on)` + `#pragma inline_depth(255)` calling `function_126df0` for old-end fade 776
// (`2407 B`, stays out of line under `/Ob1`). Body unchanged at 495.
// M3 lane 6 r327 (fast, one function of each callee file listed, all MATCH): `alternate` as TEST_FIELD_BIT(flags & 1),
// the two final flag bits as TEST_FIELD_BIT(flags & 2) and (flags & 4), a const track definition pointer and
// `start_with_fade` through TEST_FIELD_BIT 495 each (same code); the lookup identifier preset to `identifier` and
// replaced under `if (combine_sources)` 567. Body unchanged at 495.
// M3 lane 15 r233 (fast, control 495 at 2504/2518 B, +0x4): the energy loop's squares written as
// `(gains[i] * gain) * (gains[i] * gain)` 495, `definition->tracks + i` 495 and the lookup identifier as an if/else
// 495 (the same code each); `state == 0 || state == 1` for the shift test 625 (2500 B); the loop test written
// `track_count > i` 496. Reading: this build cuts the track pointer into seven short pieces (none spans the loop)
// while the track definition keeps one 29-reference web in EBP; retail keeps the track whole in EBP. Body unchanged at
// 495.
// M3 lane GB r168 (14 untried compiled fast trials with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050,
// 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH every run, 0 caveats; control 495 at 2504/2518 B, +0x4, fr=0x3c,
// al=458, mk=127; body unchanged): on main, chained `next_state = field_c_4 = ...` through either a reference-returning
// or value-returning 1-byte phase wrapper ties 495 (identical code, proving retail's start-arm `field_c_4` reload needs
// separate assignments with the reference-returning wrapper); `start_sound_index` local 590 (2518/2518 B, fr=0x3c); merged
// playback `function_126df0` with ternary duration 628 (2520 B, fr=0x40); 4-float fill helper on `listener_gains` alone
// (keeping raw `gains[4]`) 712 (2518 B, fr=0x3c); file-local inline old-end fade helper 783 (2397 B, left out of line
// under `/Ob1`). On the reference-returning phase + interleaved-impulse base: chained phase assignments 592 (2508 B,
// fr=0x3c, 767/767 insns, no start reload); stop-arm re-indexing keeping `end_flags` 612 (2522 B, fr=0x40, track in EBP,
// start reload kept) and without `end_flags` 724 (2575 B); file-local inline track-state helpers 675 (2496 B, mk=119);
// guard-scoped `alternate` alone 695 (2488 B, mk=114); guard-scoped `alternate` + track-state helpers + `start_sound_index`
// + local impulse bit-set struct without `end_flags` 676 (2497 B, +0x1c, fr=0x3c, mk=111); combined `start_sound_index` +
// inline fade + merged playback 769 (2410 B; + guard `alternate` and chained phase 779). Body unchanged at 495.
// M3 lane 16 r281 (fast with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050, 0x21a080, 0x21bd00, 0x21be20 and
// 0x21b940, all MATCH each run; control 495 at 2504 B): `alternate` declared inside the definition guard re-measured on
// this body 656 (2488 B, first difference +0x1c); the track pointer declared ahead of the track definition 615 (2503 B);
// `start_with_fade` formed ahead of the post-walk `continue` test 499 (2503 B); the walk's `previous` declared ahead of
// `next` and used for its first table read 631 (2506 B); only declared ahead of it 631 (2506 B). Body unchanged.
// M3 lane GB r174 (12 untried compiled fast trials with 0x18a7b0, 0x21d630, 0x21aeb0, 0x21b070, 0x21cf80, 0x21a050,
// 0x21a080, 0x21bd00, 0x21be20 and 0x21b940 all MATCH every run, 0 caveats; control 495 at 2504/2518 B, +0x4; body
// unchanged): a typed listener-transform array in `s_looping_sound_system` replacing raw `+0x90 + listener * 0x48`
// arithmetic and closing `byte_flags_set` with direct `(flags & 2) != 0` / `(flags & 4) != 0` masks both tie 495
// (`2504 B`, same code); testing `(definition->flags & 0x80) != 0` ahead of `source->audible != 0` in
// `combine_sources` 503 (`2504 B`); `for (short gain_index = 0; gain_index < 4; ++gain_index)` in both energy loops
// 525 (`2501 B`); dropping the one-use `duration` local in the old-end fade block 543 (`2500 B, +0x2`); reusing
// `alternate_end && impulse_end` in the stop fade-out duration ternary 601 (`2523 B`); `if (fade_duration > 0.f)` in
// the stop arm 633 (`2509 B`); direct `(track_definition->flags & 2) != 0` / `(& 4) != 0` masks for `impulse_start`
// and `impulse_alternate` 639 (`2521 B`); right-shift alternate-state masks `(0x58 >> track->field_c_4) & 1` 641
// (`2487 B`); testing `sound->playing_sound_count == 0` first in the early stop guard 642 (`2520 B`); post-sum
// ternary `scale = total > 1.f ? 1.f / total : 1.f` 701 (`2488 B`); `state >= 0 && state < 2` for the creation state
// test 737 (`2500 B`). Body unchanged at 495.
// @retail 0x21a250
bool function_21a250(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_type_99c531 *source, long state, dword flags, real fade_duration)
{
	bool alternate = (flags & 1) != 0;
	bool result = state == 2;
	if (definition_index != NONE)
	{
		if (looping_sound_system_available())
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
			bool combine_sources = source->audible != 0 && (definition->flags & 0x80);
			long lookup_identifier = combine_sources ? definition_index | 0x6000 : identifier;
			long index = function_21cf80(definition_index, lookup_identifier);
			bool created = false;
			result = true;
			if (index != NONE)
			{
				if ((flags & 0x10) && state == 0)
					state = 1;
			}
			else if ((1 << state) & 3)
			{
				index = function_21aeb0(definition_index, (short)sound_flags, lookup_identifier, controller_definition_index);
				created = true;
			}
			else
				goto done;
			if (index != NONE)
			{
				s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
				sound->sound_class = (short)sound_flags;
				if (!TEST_FIELD_BIT(((s_looping_source_flags *)source)->flag1))
					sound->source = *source;
				function_21d060(definition_index, &sound->source);
				if (combine_sources)
				{
					if (sound->update_phase != *((byte *)g_4e6380 + 0x7f))
						memset(sound->listener_gains, 0, sizeof(sound->listener_gains));
					s_looping_source_tail *tail = (s_looping_source_tail *)sound->source.unknown30;
					real maximum = TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag3) ? tail->value38 : definition->maximum_distance;
					real distance;
					long listener = function_127d00(&sound->source, maximum, &distance);
					if (listener != NONE)
					{
						real minimum = TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag2) ? tail->value34 : definition->minimum_distance;
						minimum = minimum > 0.001f ? minimum : 0.001f;
						real gain = function_192d70(minimum, maximum, distance);
						point3f position;
						sound_source_get_position((s_sound_location_source const *)&sound->source, listener, &position);
						if (sound->source.audible == 1)
						{
							function_142700((transform4x3f const *)((byte *)g_4e6380 + 0x90 + listener * 0x48), &position, &position);
						}
						if (distance > minimum)
							function_30bf0((vector3f *)&position);
						real gains[4];
						function_192ce0(&position, gains, true);
						real scale = 1.f;
						real total = 0.f;
						long gain_index = 0;
						do
						{
							real value = gains[gain_index] * gain;
							total += value * value;
							++gain_index;
						} while (gain_index < 4);
						if (total > 1.f)
							scale = 1.f / total;
						gain_index = 0;
						do
						{
							sound->listener_gains[gain_index] += gains[gain_index] * scale * gain;
							++gain_index;
						} while (gain_index < 4);
					}
					sound->sound_class &= ~2;
				}
				sound->update_phase = *((byte *)g_4e6380 + 0x7f);
				if ((state == 2 || (sound->flags & 8)) && sound->playing_sound_count == 0)
					function_21b070(index);
				else
				{
					result = false;
					for (long i = 0; i < definition->track_count; ++i)
					{
						looping_sound_track_definition *track_definition = &definition->tracks[i];
						s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + i;
						dword *seed = &g_4e7408->seed;
						if (definition->flags & 0x30)
							seed = &track->field_8_4;
						bool track_alternate = alternate;
						if (track_definition->alternate_start_sound_index == NONE && track_definition->alternate_loop_sound_index == NONE &&
							track_definition->alternate_end_sound_index == NONE && track_definition->alternate_transition_sound_index == NONE &&
							!(track_definition->flags & 0x14))
							track_alternate = false;
						if (created)
						{
							track->gain = sound->source.scale;
							track->completed_count = 0;
						}
						if (created || track->sound_index == NONE)
						{
							track->sound_index = NONE;
							track->field_c_4 = track_alternate ? 3 : 0;
							track->next_state = track->field_c_4;
						}
						if (state == 0 && track_definition->start_sound_index != NONE)
						{
							long old_end = looping_sound_find_sound(index, track_definition->end_sound_index, NONE, (short)i);
							if (!(track_definition->flags & 1))
								track->sound_index = function_21b940(index, track_definition->start_sound_index, NONE, (short)i, 1, seed);
							else
							{
								function_21b940(index, track_definition->start_sound_index, NONE, (short)i, 0, seed);
								if (old_end != NONE)
								{
									real duration = track_definition->fade_in_duration;
									s_looping_track_sound *playing = track_sound_get(g_4e637c, old_end);
									playing->fade_gain_bits = function_12a810(old_end);
									playing->fade_curve = 1;
									playing->fade_start_time = (long)(duration * 1000.f);
									playing->fade_end_time = NONE;
									word_flags_set(&playing->flags, 7, true);
								}
								looping_sound_fade_in(track->sound_index, 1, track_definition->fade_in_duration);
							}
							track->field_c_4 = 0;
							track->next_state = track->field_c_4;
						}
						if (state != 2 && !(sound->flags & 8))
						{
							long next_definition = NONE;
							long local_2e47c8 = NONE;
							dword impulse_states = track_definition->flags & 1;
							bool impulse_start = TEST_FIELD_BIT((track_definition->flags >> 1) & 1);
							bool impulse_alternate = TEST_FIELD_BIT((track_definition->flags >> 2) & 1);
							if (impulse_start)
								impulse_states |= 4;
							else
								impulse_states &= ~4;
							if (impulse_start)
								impulse_states |= 0x40;
							else
								impulse_states &= ~0x40;
							if (impulse_alternate)
								impulse_states |= 8;
							else
								impulse_states &= ~8;
							if (impulse_alternate)
								impulse_states |= 0x20;
							else
								impulse_states &= ~0x20;
							bool current_alternate = ((1 << track->field_c_4) & 0x58) != 0;
							if (track->field_c_4 == track->next_state ||
								*(long *)((byte *)track_definition + g_44a188[track->next_state] + 4) == NONE || track_alternate != current_alternate)
							{
								long next = track_alternate ? g_44a16c[track->field_c_4] : g_44a150[track->field_c_4];
								long previous = track->field_c_4;
								while (next != previous)
								{
									long offset = g_44a188[next];
									byte *reference = offset == NONE ? NULL : (byte *)track_definition + offset;
									if (reference && *(long *)(reference + 4) != NONE)
									{
										if (!(impulse_states & (1 << next)))
										{
											next_definition = *(long *)(reference + 4);
											break;
										}
										local_2e47c8 = *(long *)(reference + 4);
									}
									previous = next;
									next = track_alternate ? g_44a16c[next] : g_44a150[next];
								}
								track->next_state = (char)next;
								if (local_2e47c8 != NONE)
									function_21b940(index, local_2e47c8, NONE, (short)i, 0, seed);
							}
							if (next_definition == NONE && track_alternate == (((1 << track->field_c_4) & 0x58) != 0))
								continue;
							bool start_with_fade = state == 0 && (track_definition->flags & 1);
							if (track->sound_index != NONE && !start_with_fade)
							{
								s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
								if (playing->definition_index == next_definition ||
									track_alternate == (((1 << track->field_c_4) & 0x58) != 0) || !(track_definition->flags & 4))
									continue;
								long replacement = NONE;
								if (next_definition != NONE)
								{
									replacement = function_21b910(index, next_definition, NONE, (short)i, 2, seed);
									if (replacement == NONE)
										continue;
								}
								function_126df0(1, replacement, track->sound_index, track_definition->crossfade_duration);
								track->sound_index = replacement;
								track->field_c_4 = track_alternate ? 4 : 1;
								track->next_state = track->field_c_4;
							}
							else if (next_definition != NONE)
							{
								s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[next_definition & 0xffff].bytes;
								s_looping_sound_tables *tables = (s_looping_sound_tables *)g_51ebd4;
								s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
								real pitch = ((real)bounds->upper - (real)bounds->lower) * track->gain + (real)tables->classes[playback->sound_class].pitch + (real)bounds->lower;
								short arg_58ecd0 = function_218f50(playback, NONE, pitch);
								long replacement = looping_sound_find_sound(index, next_definition, arg_58ecd0, (short)i);
								if (replacement == NONE)
									replacement = function_21b940(index, next_definition, arg_58ecd0, (short)i, 2, seed);
								if (replacement != NONE)
								{
									if (state == 0)
									{
										if (track_definition->flags & 1)
											function_126df0(1, replacement, NONE, track_definition->fade_in_duration);
									}
									else
										function_126df0(1, replacement, NONE, 0.5f);
									track->sound_index = replacement;
									track->field_c_4 = track->next_state;
								}
							}
						}
						else if (sound->state != 2)
						{
							if (fade_duration != 0.f)
							{
								if (track->sound_index != NONE)
									looping_sound_fade_out(fade_duration, track->sound_index);
								continue;
							}
							dword current_alternate = (1 << track->field_c_4) & 0x58;
							bool alternate_end;
							long end_definition;
							bool impulse_end;
							dword end_flags = track_definition->flags;
							if (current_alternate && ((end_flags & 0x10) || track_definition->alternate_end_sound_index != NONE))
							{
								end_definition = track_definition->alternate_end_sound_index;
								alternate_end = true;
								impulse_end = TEST_FIELD_BIT((end_flags >> 4) & 1);
							}
							else
							{
								end_definition = track_definition->end_sound_index;
								alternate_end = false;
								impulse_end = TEST_FIELD_BIT((end_flags >> 1) & 1);
							}
							if (track->sound_index != NONE)
							{
								if (!impulse_end && end_definition == NONE && (definition->flags & 2))
									continue;
								if (impulse_end || end_definition == NONE)
								{
									real duration = current_alternate && (end_flags & 0x10) ?
										track_definition->alternate_fade_out_duration : track_definition->fade_out_duration;
									looping_sound_fade_out(duration, track->sound_index);
								}
							}
							if (end_definition != NONE)
							{
								if (impulse_end)
									function_21b940(index, end_definition, NONE, (short)i, 0, seed);
								else if (track->sound_index != NONE)
								{
									s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
									if (playing->channel_index != NONE)
									{
										track->next_state = alternate_end ? 6 : 2;
										playing->state = 3;
									}
								}
							}
						}
					}
					s_type_99c531 *stored_source = &sound->source;
					if (sound->playing_sound_count == 0 && function_127d00(stored_source, TEST_FIELD_BIT(((s_looping_source_flags *)stored_source)->flag3) ?
						((s_looping_source_tail *)stored_source->unknown30)->value38 :
						((looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes)->maximum_distance, NULL) == NONE)
						function_21b070(index);
					else
					{
						byte_flags_set(&sound->flags, 0, alternate);
						byte_flags_set(&sound->flags, 1, TEST_FIELD_BIT((flags >> 1) & 1));
						byte_flags_set(&sound->flags, 2, TEST_FIELD_BIT((flags >> 2) & 1));
						sound->state = (byte)state;
					}
				}
			}
			else
				result = false;
		}
	}
	else
		result = true;
done:
	return result;
}
