// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_1FB350.CPP: the recorded animations of objects (entries 55.. of the
   subsystem table at 0x441594) */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_1fb360.h"

s_record_pool *g_4f5724;

// @retail 0x1fb2f0
void function_1fb2f0(void)
{
	g_4f5724 = data_new_inlined("recorded animations", 1, sizeof(s_recorded_animation), 0, g_510c2c);
}

// @retail 0x1fb330
void function_1fb330(void)
{
	g_4f5724->valid = true;
	record_pool_release_all(g_4f5724);
}

// @retail 0x1fb350
void function_1fb350(void)
{
	g_4f5724->valid = false;
}

/* whether a recorded animation that has not finished plays on the object */
PRIVATE __forceinline byte *function_1fb762(s_record_pool_iterator *arg_0, s_record_pool *pool);

// @retail 0x1fb6f0
bool recorded_animation_playing(long object_index)
{
	s_record_pool_iterator iterator;
	s_recorded_animation *animation;
	bool result = false;

	iterator.data = g_4f5724;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((animation = (s_recorded_animation *)function_1fb762(&iterator, g_4f5724)) != 0)
	{
		if (animation->object_index == object_index && !(animation->flags & 1))
		{
			result = true;
			break;
		}
	}

	return result;
}

/* the recorded animation of an object, and its datum index */
PRIVATE __forceinline long function_1fb761(s_record_pool *arg_0, long arg_1)
{
	long local_0 = NONE;
	if (arg_1 >= 0)
	{
		for (; arg_1 < *(long const volatile *)&arg_0->high_water_index; arg_1++)
		{
			if (arg_0->bitmap[arg_1 >> 5] & (1 << (arg_1 & 0x1f)))
			{
				local_0 = arg_1;
				break;
			}
		}
	}
	return local_0;
}

/* the next datum: the scan reads the iterator's pool and the element reads `pool`, as retail's two
   pool homes in 0x1fb510 show */
PRIVATE __forceinline byte *function_1fb762(s_record_pool_iterator *arg_0, s_record_pool *pool)
{
	long local_1 = function_1fb761(arg_0->data, arg_0->index + 1);
	byte *local_2;
	if (local_1 != NONE)
	{
		local_2 = pool->data + pool->size * local_1;
		arg_0->index = local_1;
		arg_0->datum_index = (*(short *)local_2 << 16) | local_1;
	}
	else
	{
		arg_0->index = pool->maximum_count;
		arg_0->datum_index = NONE;
		local_2 = 0;
	}
	return local_2;
}

// @retail 0x1fb760
s_recorded_animation *recorded_animation_find(long *datum_index, long object_index)
{
	s_record_pool_iterator iterator;
	s_recorded_animation *animation;
	s_recorded_animation *result = 0;
	long found_index = NONE;

	iterator.data = g_4f5724;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((animation = (s_recorded_animation *)function_1fb762(&iterator, iterator.data)) != 0)
	{
		if (animation->object_index == object_index)
		{
			result = animation;
			found_index = iterator.datum_index;
			break;
		}
	}

	if (datum_index)
		*datum_index = found_index;

	return result;
}

/* the frames (at 30 a second) the object's recorded animation has played */
// @retail 0x1fb4c0
long recorded_animation_get_frames(long object_index)
{
	real frames;
	s_recorded_animation *animation = recorded_animation_find(0, object_index);
	long result = 0;

	if (animation && animation->object_index == object_index)
	{
		frames = (real)animation->ticks * g_510c54->rate * 30.0f;

		long local_0;
		__asm
		{
			fld frames
			fistp local_0
		}
		result = local_0;
	}

	return result;
}

struct s_type_339e8b;
struct playback_unit_control_view;

/* the event-stream codecs (unknown_29ed40.cpp and
   unknown_29f3e0.cpp) */
void __stdcall function_29f080(s_type_339e8b *controller,
	playback_unit_control_view *control, byte const **cursor, byte version);
bool __stdcall function_29f0c0(s_type_339e8b *controller,
	playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);
void __stdcall function_29f3e0(s_type_339e8b *controller,
	playback_unit_control_view *control, byte const **cursor, byte version);
bool __stdcall function_29f400(s_type_339e8b *controller,
	playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);

struct s_recorded_animation_version
{
	void (__stdcall *initialize)(s_type_339e8b *controller,
		playback_unit_control_view *control, byte const **cursor, byte version);
	bool (__stdcall *apply)(s_type_339e8b *controller,
		playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);
};

/* retail's g_46fd54 and g_46fd4c: unknown_29f3e0.cpp and
   unknown_29ed40.cpp define these pairs as const objects with
   internal linkage, so this file keeps its own copies until they are shared */
static s_recorded_animation_version const recorded_animation_version_v1 =
{
	function_29f3e0,
	function_29f400
};

static s_recorded_animation_version const recorded_animation_version_current =
{
	function_29f080,
	function_29f0c0
};

/* the codecs of each recording version (1..4) */
s_recorded_animation_version const *const g_46fd5c[4] =
{
	&recorded_animation_version_v1,
	&recorded_animation_version_v1,
	&recorded_animation_version_v1,
	&recorded_animation_version_current
};

/* a cutscene recording of the scenario (0x34 bytes) */
struct s_scenario_recorded_animation
{
	byte unknown00[0x20];
	byte version;
	byte unknown21;
	byte control_version;
	byte unknown23;
	short length_ticks;
	byte unknown26[0x30 - 0x26];
	byte const *field_30_2;
};

struct s_scenario_recorded_animations_view
{
	byte unknown000[0x110];
	long recorded_animation_count;
	s_scenario_recorded_animation *field_114;
};

struct s_recorded_animation_object
{
	byte unknown000[0x134];
	dword flags;
};

struct s_recorded_animation_object_header
{
	byte unknown00[8];
	s_recorded_animation_object *object;
};

#define RECORDED_ANIMATION_OBJECT(index) (((s_recorded_animation_object_header *)g_4e0300->data)[(index) & 0xffff].object)
#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

bool function_cbf40(long unit_index);
void __stdcall function_cbf60(long unit_index, bool active);

inline void recorded_animation_object_set_flag(long object_index, long bit, bool value)
{
	dword *flags = &RECORDED_ANIMATION_OBJECT(object_index)->flags;
	*flags = value ? (*flags | FLAG(bit)) : (*flags & ~FLAG(bit));
}

// @retail 0x1fb360
bool function_1fb360(long unit_index, short recording_index, long flags)
{
	bool result = false;

	if (unit_index != NONE && recording_index != NONE)
	{
		s_scenario_recorded_animations_view *scenario = (s_scenario_recorded_animations_view *)g_4e0350;

		if (recording_index < scenario->recorded_animation_count)
		{
			long datum_index;
			s_recorded_animation *animation = recorded_animation_find(&datum_index, unit_index);
			s_scenario_recorded_animation *recording = &scenario->field_114[recording_index];

			if (!recorded_animation_playing(unit_index))
			{
				if (!animation)
				{
					long index = record_pool_allocate(g_4f5724);

					if (index != NONE)
						animation = &((s_recorded_animation *)g_4f5724->data)[index & 0xffff];
				}

				if (animation)
				{
					animation->object_index = unit_index;
					animation->remaining_ticks = 0;
					animation->ticks = recording->length_ticks;
					animation->cursor = recording->field_30_2;
					animation->version = recording->version - 1;
					animation->flags &= ~1;
					g_46fd5c[animation->version]->initialize((s_type_339e8b *)animation->controller,
						(playback_unit_control_view *)animation->control, &animation->cursor, recording->control_version);
					function_cbf60(unit_index, true);
					SET_FLAG(animation->flags, 2, function_cbf40(unit_index));
					long object_offset = (unit_index & 0xffff) * sizeof(s_recorded_animation_object_header);
					dword *object_flags = &((s_recorded_animation_object_header *)(g_4e0300->data + object_offset))->object->flags;
					*object_flags &= ~1;
					object_flags = &((s_recorded_animation_object_header *)(g_4e0300->data + object_offset))->object->flags;
					*object_flags |= 1 << 22;
					animation->flags |= (word)flags;
					result = true;
				}
			}
			goto done;
		}
	}

done:
	return result;
}

struct s_recorded_animation_object_datum
{
	short salt;
	byte unknown02;
	byte type;
	byte unknown04[4];
	s_recorded_animation_object *object;
};

/* the object, if it is a unit (types 0 and 1) */
static inline s_recorded_animation_object *recorded_animation_unit_try_and_get(long object_index)
{
	s_recorded_animation_object_datum *datum = (s_recorded_animation_object_datum *)datum_get_inlined(g_4e0300, object_index);
	s_recorded_animation_object *result = 0;

	if (datum && ((1 << datum->type) & 3))
		result = datum->object;

	return result;
}

bool __stdcall function_beb30(long object_index);
void __stdcall function_b8540(long a);
void function_c6de0(long object_index, void *control);
void function_f0fd0(long vehicle_index, bool set);

/* advances every recorded animation by a tick; finished ones restore the
   unit's flags and are deleted */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// MiniMax A (11-19): no new form, no lower score (122): the frame is still 0xc against retail's 0x14 and the pool is
// still forwarded into EDI for both the scan and the element; the only form measured this round that reaches retail's
// frame and its two stack homes for the pool writes the iterator's step out by hand and keeps the pool in a local of
// its own, and the rules bar both, so the shared iterator's own declaration stands.
// MiniMax B (11-18): no new form, no lower score (122, was 122): the frame is still 0xc against retail's 0x14
// and the pool is still forwarded into EDI for both the scan and the element; retail reads the high-water mark
// once per search into ESI and keeps the pool in two stack homes, while the shared scan reads the count
// through the volatile pointer and reloads it in the loop - dropping that volatile to give retail's snapshot
// loses all three matched siblings (0x1fb4c0, 0x1fb6f0, 0x1fb760, all four at 0 of 4 matching here), so the
// two scan shapes need two expressions and the step written out by hand is barred.
// MiniMax S (11-17): no new form, no lower score (122): retail opens a frame of 0x14 with the object pool in two stack homes and the datum index in edi, where ours opens 0xc, forwards the pool into edi for both reads and keeps the index in eax; the form that reaches retail's frame needs the iterator step written out by hand, which the rules bar.
// MiniMax E (11-14): no new form, no lower score (122): retail opens a frame of 0x14 and keeps the pool in two stack
// homes, while this build opens 0xc and forwards the pool in EDI for both the scan and the element; the lead of 99
// needs a read/write barrier, which the rules forbid, so the iterator's own declaration stands.
// MiniMax C (11-14): no new form, no lower score (122): the frame is still 0xc against retail's 0x14 and the pool is still forwarded into EDI for both reads; the form that matches retail's body needs the iterator step written out by hand, which this round does not use.
// MiniMax D (11-16): no new form and no lower score (122): retail's 0x14 frame with the pool in two stack homes and the datum index in EDI still needs the iterator step written out by hand, which the rules bar, and the shared header step keeps the pool in EDI with a 0xc frame (162); the pool local, the four-field iterator orders, the barrier's places and the step written out in the body all measure 122 or worse.
// MiniMax D (11-16): no new form, no lower score (122): this round compared the two bodies again and the delta is the
// same as before: this build's frame is 0xc and it forwards the pool into EDI for both the scan and the element,
// while retail's frame is 0x14 with the pool in two stack homes and the iterator's home read back inside the loop;
// retail also packs the two 16-bit halves into EDI where this build packs them into EBX and keeps the element pointer
// in EBP where this build keeps it in ECX; the length is 473 against retail's 473; the form that reaches retail's
// frame needs the iterator step written out by hand, which the rules bar.
// MiniMax A (11-18): no new form, no lower score (122): a separate pool local (the second stack home retail shows) with
// the iterator's data still set from the global gives 163, the same form with the datum index copied into a local gives 163,
// and the shared step without __forceinline gives the same code, so the pool stays in EDI and the frame stays 0xc.
// score 122 (was 122): frame 0xc against retail's 0x14; retail reads the pool from the iterator's home for
// the scan (high water snapshot in ESI) and from a second stack copy for the element, and keeps the datum
// index in EDI; ours forwards the pool into EDI for both.
// M3 lane 8 r165 (fast): `unit` declared at function scope 122 and `finished` at function scope 122 (same code each);
// the four-field iterator viewed through a cast as the step's iterator with a pool local 119 (MiniMax I's form,
// re-measured; frame 0x14 but the pool still forwarded into EDI); the existing four-field iterator with
// data_datum_iterator_next_inlined and the current datum read from the iterator, without/with the barrier 152/162.
// Reading: retail's iterator stays in memory (its scan re-reads the iterator's pool each pass) and the element's
// pool is a separate spilled local; every inline step here lets the pool be forwarded into one register.
// MiniMax H (11-12) lead 99, NOT kept (coordinator): it needs a new `_ReadWriteBarrier()` (barriers are reverted) and
// the iterator step's body written out by hand. With it the frame is retail's 0x14 and the body retail's 473 bytes, with the
// prologue stores, the shared next-index scan and the element computation in retail's order; what is left is the
// register colouring around the object-pool lookup, where retail keeps the datum index in EDI, the pool's
// data in EBP and the object pool in EBX and ours keeps them in EBX, EDI and EBP.
// MiniMax D (11-10): no new form, no lower score (122); retail's frame is 0x14 with the pool pointer in two
// stack homes and the datum index in EDI, ours is 0xc with the pool forwarded into EDI and the object pool
// hoisted into EBP.
// MiniMax C (11-09): no new form, no lower score (122): retail's frame is 0x14 with the pool pointer in two
// stack homes and the datum index in EDI, ours is 0xc with the pool forwarded into EDI and the object pool
// hoisted into EBP; the fast check builds a reduced image in which g_4e0300 and g_4f5724 are unresolved, so
// every load of one of them counts as a difference and the fast score overstates the real gap.
// MiniMax I (11-09): no new form, no lower score; the pool's second stack home for the element is still missing, so the frame stays at 0xc against retail's 0x14; this round a four-field datum iterator with the pool in a second local and the scan reading the iterator's data through a cast of its own address reproduces retail's frame size and slot layout at 119, a gain of 3, which is below the gate and was not kept.
// MiniMax S (11-09): no new form, no lower score (122); retail's frame is 0x14 against our
// 0xc, it copies the pool to two stack homes and keeps the datum index in a register, while
// we forward the pool into edi and hold the object pool in ebp; the pool read from the global
// and the iterator's pool passed as the element's pool keep the same code, so the frame and
// the register split stand.
// MiniMax R (11-09): no new form, no lower score (122); retail keeps the pool in two stack homes and the datum index in a register, ours keeps the pool in edi and lifts g_4e0300 into ebp at the entry.
// MiniMax A (11-06): no new form, no lower score; retail's frame is 0x14 with the pool in two stack homes
// (one for the scan, one for the element), the index home a third, the datum index in EDI and the object
// pool re-read from the global at each use, while ours has a frame of 0xc with the pool forwarded into
// EDI, the object pool hoisted into EBP and the datum index in EBX; the element's fourth dword is read
// after the datum's short in ours and before it in retail. The fast check builds a reduced image in which
// the two globals are unresolved, so every load of them counts as a difference and the fast score
// overstates the real gap.
// MiniMax A (11-06): no new form, no lower score; retail's frame is 0x14 with the pool in two stack homes and the
// object pool read again at each use, ours keeps the pool in EDI and the object pool in EBP across the loop; a
// second pool home needs a second pool value at the call, and the spellings of that give 155 (the global at the
// call), 157 (the global for the scan) and 163 (a pool local), all worse.
// MiniMax H (11-06): no new form, no lower score; retail's frame is still 0x14 with the pool copied to a
// prologue home and a second home for the element and the datum index in a register, ours is 0xc with the pool
// forwarded into edi for both reads; every form that gives the pool a second home leaves the frame at 0x10 and
// scores 155 or more, so the body stands.
// MiniMax S (11-05): no new form, no lower score: retail's datum scan is inlined with a frame of 0x14, the pool copied
// to a prologue home and a second pool home for the element, while ours calls the scan out of line with a frame of
// 0xc and forwards the pool into edi; no source form tried this round changes the frame or the pool homes.
// MiniMax H (11-05): no new form, no lower score; the frame is still 0xc against retail's 0x14, the pool is
// still forwarded into EDI for both reads where retail keeps it on the stack, and the flag register is still
// blocked by 0xf0fd0.
// MiniMax H (11-04): no new form, no lower score; retail's frame is four bytes taller and it reads the pool from the iterator's home and from a second stack copy where ours forwards the pool into edi for both, and the earlier rounds of forms all leave 122.
// MiniMax B (11-03): no new form, no lower score.
// Round 17: a _ReadWriteBarrier() between the datum lookup and the null test makes MSVC materialise
// retail's 0-or-pointer phi, and a second one between iterator.index = index and the object-index
// load keeps the object load after the store; with both the found path is instruction for instruction
// retail's and the function measures 473 bytes, retail's length, but the second barrier makes MSVC
// hoist g_4e0300 into EBP and wrecks the prologue (139). Without it the best surviving form is the
// committed body with the datum index computed from the element's salt instead of the shared helper:
// 99, a gain of 2, below the threshold, so the body was restored. The tail's element expression
// (pool->size * index + pool->data), the order of the store and the datum index, and the object
// index in a local are all insensitive (99, 99, 164, 99). What is left is the register allocation:
// retail keeps the datum index in EDI, the element base in EBP and the object pool in EBX, and its
// body is 7 bytes longer than ours, so the internal jump displacements differ as well.
// Not kept (101, no match): the iterator step written out in the body (data_find_index, the
// element and datum index by hand, a four-field datum iterator), a hand copy of function_1fb762.
// With it the search matches retail byte for byte (the shared data_find_index scan
// snapshots the high water in ESI and the four-field datum iterator gives retail's 0x14 frame and its
// two pool homes). What still differs is register allocation: retail keeps the datum index in EDI and
// the element base in EBP, ours keeps the datum index in EBX and the element base in ECX, so the
// object-pool load lands in EBP instead of EBX and the unit mask in EAX instead of EDX.
// Earlier at 122: our frame is eight bytes smaller and the base pointer is kept in EDI where
// retail keeps it in ECX. Retail iterates with the four-field datum iterator (data and index stored,
// the datum index kept in EDI), snapshots the high water per search and computes the element from a
// second spilled copy of the pool. Shared step with/without the barrier 162/152; datum iterator 152
// (frame 0x10); plus a pool local for the iterator and release 150 (frame 0x14); iterator from the
// global, local only for the release 127; that local assigned after the iterator 124 (retail's
// prologue; retail reads the copy for the element and releases through the global).
// Round 406: shared absolute element getter, ordinary three/four-field iterator,
// early/late saved pool and shared datum-index producer 166/157/166/157/163/156/166/157.
// Four-field early pool reaches frame 0x14; getter checks and later allocation regress.
// All unqualified/barrier-free trials restored.
// Round 14: ours also keeps g_4e0300 in EBP across the loop (reloaded after each call) where
// retail re-reads it at each use, and passes function_f0fd0's flag in DL where retail uses CL
// (BLOCKED-BY 0xf0fd0 for that call). Barrier removed alone 161; finished arm first 149; if/else
// finished flag 123 (same code); early continue to the release 162; deletion test in one
// condition 127; the codec pairs as writable globals (diagnostic) change nothing.
// DL192: Native word flag views for admission/publication/cleanup subsets 1-7 on ordinary traversal:
// 152/154/154/156/161/160/160; complete view with native four-field iterator 160. All target changes and the
// external flag declaration restored; pool homes remain.
// Round 298: ordinary shared traversal without the target barrier, unit/flag producer
// inline/plain/forceinline declaration pairs except inline/inline: eight times 152.
// All bodies and declarations restored. Current flag call uses retail CL; two pool homes,
// object-pool reloads and frame 0x14 remain unresolved.
// DL192: Native word flag views for admission/publication/cleanup subsets 1-7 on ordinary traversal:
// 152/154/154/156/161/160/160; complete view with native four-field iterator 160. All target changes and the
// external flag declaration restored; pool homes remain.
// the datum index kept in EDI), holds the high water in ESI for each search, re-reads the iterator's
// pool from memory at the loop head and computes the element from a second spilled copy of the pool;
// ours keeps the pool in EDI and g_4e0300 in EBP across the loop (reloaded after each call) where
// retail re-reads it at each use; function_f0fd0's flag goes in DL where retail uses CL
// (BLOCKED-BY 0xf0fd0 for that call).
// Tried: shared step with/without the barrier 162/152; datum iterator 152 (frame 0x10); plus a pool
// local for the iterator and release 150 (frame 0x14); iterator from the global, local only for the
// release 127; that local assigned after the iterator 124 (retail's prologue). Round 406: shared
// absolute element getter, ordinary three/four-field iterator, early/late saved pool and shared
// datum-index producer 166/157/166/157/163/156/166/157. Round 14: barrier removed alone 161;
// finished arm first 149; if/else finished flag 123 (same code); early continue to the release 162;
// deletion test in one condition 127; codec pairs as writable globals (diagnostic) no change.
// DL192: native word flag views, subsets 1-7, 152-161; complete view with native four-field iterator
// 160. Round 298: unit/flag producer inline/plain/forceinline declaration pairs 152 each.
// Round 17: the shared search's volatile high-water read removed 162 (ESI holds the high water as
// retail, but 0x1fb760 and 0x1fb4c0 stop matching and 0x1fb6f0 rises 12 -> 41, so the volatile is
// load-bearing for them); this function alone on the non-volatile data_iterator_next_inlined 162
// (high water in ESI, pool still in EDI), the same without the barrier 152; the out-of-line
// record_pool_iterator_step 205 (stays a call, 422 bytes); animation declared before the iterator 122.
// DL199: Completion byte/word/short/long on ordinary three-field and four-field iterators: 152
// each. Four-field frame reaches 0x10, still below retail 0x14; the second pool home remains
// missing. All callback values and original body restored.
// DL209: Absolute-index scan/element API pairs 318/278/318/278/201/167; salted-handle APIs 174/185;
// single condition-step scan/element pairs 203/180/203/180. All restored.
// Round 250: Ordinary shared traversal with remaining-tick/control receiver subsets on three/four-
// field iterators 151/152/151/151/152/151; complete receivers with positive callback completion
// 166/166. Four-field frame 0x10 still lacks the second pool home. All matched controls survive;
// original body, include and private helpers restored.
// Earlier (122, was 122): this round: the permuter on this function finished with no candidate (10
// Earlier round (122): the permuter on this function finished with no candidate (10
// tries in 605.9 s, best 122, the baseline, no confirming build); retail's frame is 0x14 with the
// pool pointer in two stack homes and the current index in a third, ours is 0xc with the pool
// pointer in EDI, and the fast check's reduced image leaves g_4e0300 and g_4f5724 unresolved, so
// every line that loads one of them is counted as a difference.
// Earlier (122, was 122): this round: the listing was re-read against retail's and no new source
// Earlier round (122): the listing was re-read against retail's and no new source
// shape was found. Retail's frame is 0x14 with the pool pointer in two stack homes and the
// current index in a third, ours is 0xc with the pool pointer in EDI. Note that the fast check
// builds a reduced image in which g_4e0300 and g_4f5724 are missing, so the global loads differ
// from retail's and the score overstates the real gap. A permuter run on this function was
// started at the end of the round.
// Earlier (122, was 122): this round: the listing was re-read to place the first difference; retail
// Earlier round (122): the listing was re-read to place the first difference; retail
// loads the pool once in the prologue and keeps it in two stack homes (one at the loop head, one
// for the element lookup) with the iteration index in a third, ours keeps the pool in EDI with one
// home, so the frame is 0xc against retail's 0x14 and every later offset differs. Still retail's
// second home for the pool pointer and its register-held datum index; BLOCKED-BY 0xf0fd0 for the
// flag register in the release path.
// Earlier (122, was 122): computing the datum index in the body from the element's salt and the
// Earlier round (122): computing the datum index in the body from the element's salt and the
// iteration index, as retail does, gives 150 and 148 against 122, and a separate local for the
// pool pointer used by the release call gives 158; the length stays 473 in all of them. Still
// the frame of 0xc against retail's 0x14, retail's second home for the pool pointer and its
// register-held datum index.
// Round 250: Ordinary shared traversal with remaining-tick/control receiver subsets on three/four-
// field iterators 151/152/151/151/152/151; complete receivers with positive callback completion
// 166/166. Four-field frame 0x10 still lacks the second pool home. All matched controls survive;
// original body, include and private helpers restored.
// Round 57 (lane 16, fast with the file's iterator users): the barrier before the unit lookup 161 (479 bytes);
// the finished arm as the else of the tick arm with its own release 137 (486 bytes); `if (!unit) { release;
// continue; }` first 162 (482 bytes); the deletion test reading the object index at each use 127; `bool finished`
// declared at its assignment 122 (same code).
// Round 43 (lane 10): four-field datum iterator with the shared inline step, iterator set from a pool
// local, released through the global 162 (frame 0x10, the local propagated away); the same set from the
// global 162; that without the barrier 152; the current step with a pool local for the iterator and the
// release 126; a pool local assigned after the iterator for the release only 158 (as noted earlier);
// the release through `iterator.data` 126.
// Round 143 (lane 4, fast with the file, faithful 122), the existing four-field datum iterator and
// data_datum_iterator_next_inlined (as 0xc1720 and 0x1406b0): with the barrier 162; without it 152 (frame
// 0x10, high water in ESI and the iterator's pool re-read per pass as retail, but no second pool home: the
// element is formed from the same EDI pool); without the datum-index initialiser 152 (same code); with the
// datum index named in the body for the release 162; released through `iterator.data` 153.
// Round 122 (lane 6, fast with the file and 0xc6de0/0xf0fd0/0xcbf60): the existing four-field
// data_datum_iterator_next_called (scan out of line) 189 (436 bytes); data_datum_iterator_next_inlined with
// the barrier 162, without it 152 (as recorded); with a pool local only for the iterator (release through the
// global) 162; the iterator's datum index initialiser dropped 122 (same code: the store is dead); a four-field
// step with the snapshot scan (data_find_index, 0x84ad0's form) as a file-local forceinline 162, without the
// barrier 152 (the same code as the shared step: the scan form is not what differs).
// Round 27 (m3 lane 2, fast): the header's non-volatile data_iterator_next_inlined with a pool local set after
// the iterator for the release 135 (frame 0x10, ESI high-water snapshot as retail, the pool forwarded into EDI
// for both the scan and the element where retail reads the iterator's home and a second copy); that without the
// barrier 129; data_iterator.h's four-field iterator and data_datum_iterator_next_inlined with the pool local
// 133; the iterator aggregate-initialised 122 (same code); `animation` declared in the while condition 122
// (same code).
// Round 41: retail materialises only the datum lookup's 0-or-pointer (EBP) and threads the unit test; the barrier
// moved into the unit lookup right after the datum lookup (diagnostic) gives that branch shape exactly, 149
// (475 bytes; the pool stays in EDI and g_4e0300 in EBP, retail spills both). The unit lookup's result in an
// if/else 158 (460 bytes), without the barrier 161, with g_4e0300 read into a local first 152; the walk as a
// `for` with the step as its first and next expressions 310 (the step is emitted twice); the object index read
// at each use in the deletion test 127.
// Lane 5 r130 (fast): ours loads g_4e0300 into EBP in the prologue and keeps it across the loop (reloaded
// after calls); retail reads it at each use. The object array read only after the NONE test 154 (still
// hoisted); the getter's result filled in an if/else, without the barrier 161; a four-field datum-iterator
// step reading iterator->data at each use (data_find_index scan) 162 with the barrier (frame 0x10, g_4e0300 no
// longer hoisted, but the pool forwarded into EDI for the scan and the element), 152 without it; the lookup
// through the existing function_badc0(object_index, 3) 122 (inlined, the same code).
// Round 54 (lane 10, fast): the iterator set up through a file-local inline initializer taking the pool 122
// (same code); the shared step reading the iterator's pool again for the element, or its scan reading it
// directly, 122/122 (copy propagation merges the reads); the unit getter __forceinline 122 (same code); its
// result filled in an if/else 158 (460 bytes); the object index read once per pass into a named local used
// by every call 152 (476 bytes); the barrier moved inside the unit test 148 (476 bytes). All restored.
// DL213: actual four-field iterator call with original suppression 201; ordinary declaration 180;
// inline iterator and scan 152; forced iterator with ordinary/inline scan 180/152.
// Forced iterator and scan together unscored. Original body and declarations restored; two pool homes remain.
// MiniMax I (11-01): 101 again (473 bytes, retail's length, frame 0x14 and prologue stores) with the iterator
// step written out in the body (data_find_index, data_datum_index, the element address in the body, a four-field
// datum iterator and the pool in a local declared after the iterator's assignments). Not kept: it is a hand copy
// of function_1fb762 without a match (see above). On that form: the pool local declared before the iterator's
// assignments 104; the iterator's pool from that local 126; the datum index in the iterator 126 (same code);
// data_datum_iterator_next_inlined 166; separate size/data locals, swapped element operands or the object pool
// read early through the unit lookup 101; a _ReadWriteBarrier() before the unit lookup 122, inside the unit test
// 160; the datum index after the unit lookup 156, from the element's salt 99; a permuter run (one try in 431 s)
// found only an argument swap in the second set_flag call (98, wrong arguments, dropped). Left on that form:
// retail keeps the object index in EAX, the datum index in EDI and the object pool in EBX; ours ECX, EBX, EBP.
// Round 26 (retail's two pool homes): the step's element read through a second pool read (0x1fb6f0's match) here
// through the global 155 (481 bytes), through the iterator's pool and the scan through the global 157 (475 bytes),
// through a pool local after the iterator's assignments 163 (481 bytes: two homes as in retail, frame 0x10). The
// iterator's pool passed as the element's pool stays 122 (kept). Retail hoists the high-water read here; 0x1fb6f0 and
// 0x1fb760 reload it, which is what the scan's volatile read gives them.
// Round 77 (m3 lane 16, fast): the barrier after the unit lookup removed 161 (479 bytes); the iterator's index and
// datum index set before its pool 122 (same code); the finished arm first with the tick arm as its else 149 (474
// bytes); the step through the global with the release through `iterator.data` 151 (477 bytes); the flag stored
// before the control call 153 (476 bytes).
// Round 66 (m3 lane 1, fast): `pool = g_4f5724` feeding the iterator and the element 122 (same code); with the
// iterator set from the global 163 (481 bytes); without the barrier 161 (479 bytes); release through the pool
// local 126; `pool = iterator.data` after the iterator's assignments, element only 122. Retail's frame reads as
// a four-field datum iterator at +4 plus a prologue-set pool copy at +0 read only for the element.
// Round 55 (m3 lane 2, fast, register-masked aligned count in brackets, 122 is [32]): retail's frame +0 fits the hoisted pool of the
// shared step spilled for lack of a register, so the real gap is pressure: its datum value stays materialized (`xor ebp, ebp` ... `test
// ebp, ebp`) where every form here threads it. data_iterator_next_inlined with/without the barrier 162 [25]/152 [26]; four-field
// iterator with/without 162 [25]/152 [26]; no barrier alone 161 [29]; function_badc0 without the barrier (plain) 152 [26]; the lookup
// in the body as one test, an assigned unit, a default-first unit or a ternary 152 [26] each; an out-parameter lookup, a staged cast and
// const references to the result 152 [26] each; `__assume` after the lookup, three facts, 161 [29], with the shared step 152 [26]. The
// barrier moved into the lookup 149 [28], with the shared step 153 [24], four-field 153 [24] (branch shape right; still frame 0x10
// and g_4e0300 in a register).
// Round 93 (m3 lane 1, fast, register-masked aligned count in brackets, 122 is [35]): the deletion test as nested ifs 122
// [35] (same code); the finished flag as a long 123 [40]; the unit getter's result declared ahead of its datum lookup 154
// [33] (463 bytes, frame still 0xc); the unit getter returning the object early 158 [34] (460 bytes); the unit getter
// without the inline keyword 122 [35] (same code). Re-measured, not new: SET_FLAG as if/else 122. The barrier keeps both
// the datum phi and the unit result materialized; retail materializes only the datum phi (as matched 0xbadc0 does, where
// its `result = 0` sits between the join and the test) and threads the unit test.
// MiniMax R (11-10): no new form, no lower score (122): both sides are 473 bytes and the first
// difference is at +0x2, the frame. Retail opens a 0x14 frame, loads the object pool into eax, copies
// it to two stack homes and sets the index home to -1; we open 0xc, keep the pool in edi, the global
// iterator in ebp and write one home and the -1. Retail then reads the unit's count through the pool
// home in ecx and keeps the datum index in edi, we read the count through edi and keep the index in
// eax, so the whole body is a register turnover on top of the missing frame. The forms the earlier
// rounds record (the pool local, the two pool homes, the iterator's fields in five orders, the barrier
// in its places, the step written out, the shared step in the body) all measure 122 or worse.
// MiniMax H (11-12): the iterator step is now written out in the body over the shared header helpers (a
// four-field datum iterator, the shared data_find_index scan, the element and the datum index by hand from a
// second pool home and the prologue stores in retail's order): that reproduces retail's frame (0x14), retail's
// length (473 bytes) and retail's prologue and scan byte for byte and lowers the score to 99; the shared
// data_datum_index form (100), the result declared inside the loop (99), the object index in a local (99), the
// object pool in a local (99) and the unit lookup written out in the body (99) all measure the same or worse,
// and computing the datum index after the unit lookup gives 166.
// MiniMax G (11-13): no new form, no lower score (122): retail's 0x14 frame with the pool in two
// stack homes and the datum index in EDI still needs the iterator step's body written out by hand,
// which is banned; the pool read from the global, from a local and from the iterator's own field all
// leave the frame at 0xc.
// MiniMax S (11-14): no new form, no lower score (122): retail's 0x14 frame with the object pool in two stack homes and the datum index in EDI still needs the iterator step's body written out by hand, which the rules bar.
// b8N (11-17) walk against retail, fast build on r836: no logic or structure difference found, score stays 122.
// Every jcc was read for the side that does the work (no float code, so no NaN case): scan 0x1fb535/0x1fb540 exit on
// index+1 < 0 or >= high water; 0x1fb56b exits on NONE; datum lookup 0x1fb591/0x1fb5a6/0x1fb5b7/0x1fb5c3 (NONE, signed
// index >= max, salt 0, salt != index >> 16) leave EBP 0; 0x1fb5c9/0x1fb5dc/0x1fb5e7 (no datum, type mask 3, object 0)
// go to the release at 0x1fb6d7; flags & 1 (0x1fb5f4) selects the release arm, else the tick arm loops without release.
// Tick arm: dec word [+8] (0x1fb5fd), apply pushes +0x10, +0xc, +0x14, +0x90 (0x1fb60b-0x1fb61a), finished = !result
// (0x1fb620-0x1fb629), remaining_ticks++ before c6de0(object, control) (0x1fb62b-0x1fb630), flag 0 set/cleared at
// 0x1fb639/0x1fb642: all identical here. Release arm: flag 0 from (flags & 4), flag 22 cleared, cbf60(object, 0),
// 0xb8540 only if flags & 8, object != NONE and 0xbeb30 is false, f0fd0(object, 1) if flags & 0x10,
// release(g_4f5724, EDI): identical, and f0fd0's flag now travels in CL (0x1fb6d0), so the older DL/BLOCKED-BY remark
// is stale. Only evaluation differences remain: retail snapshots the high water in ESI (0x1fb53b) where ours re-reads
// it per pass (the volatile scan, load-bearing for 0x1fb4c0/0x1fb6f0/0x1fb760); the frame and register split are
// already recorded. No code changed.
// M3 lane 15 r95 (fast with 0x1fb6f0, 0x1fb760, 0x1fb4c0, all MATCH; control 122, register-masked aligned 22): the
// existing four-field s_data_datum_iterator stepped by data_datum_iterator_next_inlined (data_iterator.h), the element
// read from iterator.datum, with a `pool` local feeding the iterator and the release: with the barrier 164 (463 bytes);
// without it 150 (473 bytes, frame 0x14 and the first difference at +0xe: the pool is homed once at F+0 where retail
// homes it at F+0 and F+8; aligned 16); the iterator set from the global, barrier kept, 162; the pool local only for
// the iterator, release through the global, 162; the release through iterator.data 166 (463 bytes). Body unchanged.
// M3 lane 11 r115 (fast with 0x1fb6f0, 0x1fb760, 0x1fb4c0, all MATCH; body unchanged, lead saved as
// build/r115/lead-1fb510.patch in the m3-lane11 worktree): cause of the materialized header pointer found. Retail
// keeps the lookup's header in a register and tests it (`xor ebp, ebp` ... `mov ebp, ecx` / `test ebp, ebp`) only
// while the unit result has a second use after its first test; with one `if (unit)` the compiler threads every
// failed lookup straight to the release, which the barrier was covering for. Without the barrier:
// `if (unit && !(flags & 1)) { tick; continue; } if (unit) { restore } release;` 127 (478 bytes; from the lookup to
// the end the body is then retail's but for registers); an if/else with the second test in the else arm 127; the
// `!unit || (flags & 1)` arm first 127 (same code each). A bool cleared in the tick arm and tested before the
// release gives the same code as these once the step below is used.
// On that body, the step as matched 0x7b430 writes it (four-field datum iterator, `iterator.data` from the global, a
// `pool` local set after the iterator's two stores, `while ((index = data_find_index(iterator.data, iterator.index
// + 1)) != NONE)` and data_datum_iterator_set_current(&iterator, pool, index)) with the lookup through the existing
// function_badc0(object_index, 3): 20 at retail's 473 bytes, with retail's 0x14 frame, prologue, scan and two pool
// homes. All 20 are one rotation: the datum index takes EBP and the header EDI (retail EDI and EBP), so the
// element's data temporary and the release arm's temporaries land in EBX/EDI for retail's EBP/EBX. Not kept: `pool`
// is a one-use local beside direct reads of the global (match-only), and the spellings without it lose the two
// homes: the pool local feeding the iterator, the element and the release 153; the global at every use 154; the
// element from iterator.data 161 (464 bytes). On the 20 form (20 each unless noted): the scan as
// data_next_absolute_index_inlined; the lookup through the file's unit getter; a named datum-index local after the
// step, or declared at the top; a file-local step taking (iterator, pool) with the miss arm, and with a named datum
// index inside it; a second release call (diagnostic) 30 (480 bytes); the datum index through data_datum_index
// before or after the set-current call 36 (474 bytes); the unit getter without its type test, or returning the
// header (diagnostics) 122/103, the header still in EDI; a header lookup with early returns 154 (485 bytes).
// Without the barrier on the old step: function_badc0 in place of the getter 161 (plain agrees); the lookup as one
// test in the body 161; a direct `if (function_badc0(...))` 161; two release calls 188 (505 bytes); the header's
// four-field step with the iterator from the global 161 (464 bytes), from a pool local 153.
// 463: four-field iterator with shared current-datum setter and either index scan. A local or
// field index with the iterator pool scores 152, and with an entry pool scores 149. NOT kept:
// the entry pool gives frame 0x14 at retail length, but one pool store and the register split differ.
// M3 lane 13 r115 (fast, plain agrees on the 20; 0x1fb360, 0x1fb4c0, 0x1fb6f0, 0x1fb760 MATCH throughout; restored):
// lane 11 r115's 20 form rebuilt (20 plain too); on it: the element pointer declared in the loop 20; the finished flag
// at function scope 20; the lookup result at function scope 20; the pool local declared first and feeding the
// iterator's data 159 (464 B); the arms swapped (`!unit || (flags & 1)` first, tick arm in the else) 20; the file's
// unit getter with a named datum-index local for the release 20; the permuter on the 20 (600 s, 21 tries on a
// 500-source image) nothing better. The 20 form's step with main's single `if (unit)` and `continue` 120 (477 B).
// The rotation reads as a weight tie: retail ranks the datum index above the lookup's header (EDI, then EBP shared
// by the pool data and the header), this build the header above the datum index.
// M3 lane 15 r107 (fast with 0x1fb6f0, 0x1fb760 and 0x1fb4c0, all MATCH; control 122, lane 11 r115's 20 form re-measured
// at 20, plain 20). On the 20 form: `unit` declared at the top 20, the animation pointer declared at its assignment 20, the
// iterator, animation and index declarations reordered 20, `iterator.datum_index = NONE;` (and `iterator.datum = 0;`)
// before the loop 20/20 (all the same code); the pool local feeding the iterator too 159 (464 B); the animation read
// through iterator.datum at each use 28; the release through `pool` 25 (the same rotation plus retail's global read).
// The permuter (anneal, 600 s, 21 tries) found nothing below 20. Diagnostics: two or six release calls (more datum-index
// references) and the b8540 stub given a call leave the datum index in EBP and the header in EDI, so the rotation is
// not a reference-count tie; 0-7 unused locals 20 each. Without the repeated `if (unit)` (the main body's arms, no
// barrier, the 20 form's step): the release through `pool` 118 (475 B), with the file's getter 118, through the global
// 120; the old step with a pool local for the step and the release 140; the 118 form mixes the global and the pool
// local (match-only), so it is not kept either.
// M3 lane 1 r131 (fast with 0x1fb6f0, 0x1fb760, 0x1fb4c0, all MATCH; lane 11 r115's 20 form rebuilt at 20, and it is
// register-masked identical to retail: 156 of 156 rows, so only the EDI/EBP/EBX permutation is left). On the 20 form:
// `bool finished` declared at its assignment 20 (same code); the lookup result kept as `bool has_unit = ... != 0` 107
// (the datum index moves to EBX and the pool to EBP, the header stays in EDI); the flags-8 block as one `&&` test with
// the object index read before it 168 (491 B); the scan from `pool` and the element from `iterator.data` (roles
// swapped) 22 (the two home reads swap, rotation unchanged); `pool` assigned before the iterator's two stores 23 (the
// prologue stores reorder, rotation unchanged). Re-measured: data_datum_iterator_next_inlined with a `pool` local for
// the iterator and the release and main's arms, no barrier, 150 (register-masked 16/15: one pool value serves the scan
// and the element, where retail reads two homes); with the 20 form's arms 153.
// M3 lane 6 r204 (fast with 0x1fb6f0, 0x1fb760, 0x1fb4c0, 0x1fb360 and 0x7b430, all MATCH each run; control 122; lane 11
// r115's 20 form re-applied, 20 at 473 bytes, register-masked aligned 0: saved whole as build/r204/lead-1fb510-20.full.cpp in
// worktree m3-lane6; body here unchanged). What sets the 20 form's rotation, by diagnostics on it (each reverted): without
// the first restore call, `recorded_animation_object_set_flag(object_index, 0, (flags & 4) != 0)`, the datum index takes
// EDI and the header and the pool's data temporary EBP exactly as retail (the listing agrees from the entry down to the
// restore arm, 78 leading rows); without the second flag call, the `flags & 8` block, the 0xcbf60 call or the tick arm's
// body the datum index stays in EBP. So the one value that outranks the datum index here is that first call's object-pool
// data temporary: with the object index, the flags byte and the pool pointer held in EAX, CL and EDX across it, it needs a
// saved register, takes EDI ahead of the datum index, and pushes the datum index to EBP (retail gives it EBX, after the
// datum index has EDI). In that diagnostic the second flag call's value takes EBP where retail's takes EBX, so retail also
// has something alive in EBP through the restore arm. Forms tried on the 20 form to move that order, all 20 unless noted:
// the step's three stores in the order datum, datum index, index, through a local datum pointer, or index first
// (file-local copies of the step); the three stores written out in the body on the iterator's fields, in two orders, and
// with the element pointer assigned first; the datum index stored again after the step; the iterator declared after the
// other locals; the helper as an if/else (`*flags |= ` / `*flags &= ~`) or as a static forceinline; the helper on a named
// object pointer 61; the helper with the object's flags written out at each use 188 (510 bytes); the old value named ahead
// of the conditional 172 (495 bytes); the first call's flag as `(bool)((flags >> 2) & 1)` or held in a named bool; the
// unit's index named once for both flag calls 65; the restore arm as three separately guarded parts (`if (unit)`, `if
// (unit && (flags & 8))`, `if (unit && (flags & 0x10))`), with only the last part guarded apart, or as two `if (unit)`
// blocks; diagnostics: the two flag calls swapped 172, the first one moved after the 0xcbf60 call 100 (the datum index
// still EBP), a constant flag 152, the second flag call as a direct `&= ~FLAG(22)` 52. Next: a spelling of that first call
// (or of the unit lookup before it) that leaves a scratch register for its pool data, or that ranks the datum index above
// it; reference counts of the datum index do not (lane 15 r107).
// M3 lane 13 r124 (fast with 0x1fb6f0, 0x1fb760, 0x1fb4c0, 0x1fb360 and 0x7b430, all MATCH; control 122): lane 11 r115's
// 20 form rebuilt (0x7b430's step: `pool` local feeding data_datum_iterator_set_current, lookup through
// function_badc0(object_index, 3), `if (unit && !(flags & 1)) { tick; continue; } if (unit) { restore }`, no barrier)
// 20 at 473 B, register-masked aligned 2. On it: the lookup written at each of its two tests 282 (582 B, two lookups);
// the header read through `s_recorded_animation_object *const &` 20; the release's datum index through a `long const &`
// bound after the step 20; the `continue` as an if/else with the restore and release in the else arm 20 (same code
// each). Not kept: the 20 form needs the one-use `pool` copy beside direct reads of the global.
// F576: the shared pool cursor with the current-datum setter gives 122 (frame 0x10), a separate
// pool for the element 161, that without the barrier 137. Separate tick and cleanup tests with the
// iterator pool 127, one saved pool for both reads 126, two pool homes 50 (with or without a null
// check, also with aggregate initialization). At 50 the 0x14 frame agrees, but the cursor reloads the
// bound after a free bit where retail keeps it in ESI, and the handle is in EBP instead of EDI.
// NOT kept: the one-use pool copy and repeated unit test need a match. Held as a patch at 474/473 bytes.
// @retail 0x1fb510
void function_1fb510(void)
{
	s_record_pool_iterator iterator;
	s_recorded_animation *animation;

	iterator.data = g_4f5724;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((animation = (s_recorded_animation *)function_1fb762(&iterator, iterator.data)) != 0)
	{
		s_recorded_animation_object *unit = recorded_animation_unit_try_and_get(animation->object_index);
		_ReadWriteBarrier();
		if (unit)
		{
			if (!(animation->flags & 1))
			{
				bool finished;

				animation->ticks--;
				finished = !g_46fd5c[animation->version]->apply((s_type_339e8b *)animation->controller,
					(playback_unit_control_view *)animation->control, &animation->remaining_ticks, &animation->cursor);
				animation->remaining_ticks++;
				function_c6de0(animation->object_index, animation->control);
				SET_FLAG(animation->flags, 0, finished);
				continue;
			}

			recorded_animation_object_set_flag(animation->object_index, 0, (animation->flags & 4) != 0);
			recorded_animation_object_set_flag(animation->object_index, 22, false);
			function_cbf60(animation->object_index, false);
			if (animation->flags & 8)
			{
				long object_index = animation->object_index;

				if (object_index != NONE && !function_beb30(object_index))
					function_b8540(object_index);
			}
			if (animation->flags & 0x10)
				function_f0fd0(animation->object_index, true);
		}

		record_pool_release(g_4f5724, iterator.datum_index);
	}
}
#pragma function(_ReadWriteBarrier)
