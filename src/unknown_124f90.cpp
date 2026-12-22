// @flags /O2 /arch:SSE /Gr
#include "pool_storage.h"
/* UNKNOWN_124F90.CPP: the playing sounds and their definitions: per-sound
   overrides of the definition's class (distances, cone angles and gain) and
   the random gain and pitch drawn from the class. */

#include "unknown_11c920.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include "unknown_0259d0.h"
#include "data_array.h"
#include "unknown_218850.h"
#include "unknown_2ae170.h"
#include "unknown_124f90.h"
#include "unknown_218ac0.h"
#include "unknown_21e230.h"
#include "bit_vector.h"
#include "unknown_221810.h"
#include "sound_driver.h"
#include "crc.h"
#include "location_zones.h"
#include <xtl.h>
#include <string.h>
#include <float.h>
#include <math.h>
#include "matrix_transform.h"
#include "vector_products.h"

#define k_pi 3.14159274f
#define PIN(value, lower, upper) ((lower) > (value) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* a sound being played */
struct s_sound
{
	word flag0 : 1;
	word flag1 : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word override_inner_cone_angle : 1;
	word override_outer_cone_angle : 1;
	word override_outer_cone_gain : 1;
	word unknown00 : 9;
	byte unknown02[6];
	word flag8_0 : 1;
	word flag8_1 : 1;
	word flag8_2 : 1;
	word flag8_3 : 1;
	word unknown08 : 12;
	word unknown0a_0 : 11;
	word flag0a_11 : 1;
	word unknown0a : 4;
	byte unknown0c[0x28];
	real minimum_distance;
	real maximum_distance;
	word inner_cone_angle;
	word outer_cone_angle;
	long outer_cone_gain;
};

/* a sound class, in the sound globals (0x38 bytes) */
struct s_sound_class
{
	real minimum_distance;
	real maximum_distance;
	real skip_fraction_scale;
	byte unknown0c[4];
	long gain_base;		/* decibels, as real bits */
	long gain_variance;
	short pitch_lower;
	short pitch_upper;
	real inner_cone_angle;
	real outer_cone_angle;
	long outer_cone_gain;
	byte unknown28[0x10];
};

struct s_sound_globals_classes_view
{
	byte unknown00[4];
	s_sound_class *classes;
};

/* how a sound class is ducked while an ambience plays (16 bytes): its gain
   in decibels (real bits), faded in, held, and faded out */
struct s_sound_class_ducking
{
	s_decibels gain;
	real fade_in_time;
	real hold_time;
	real fade_out_time;
};

/* a sound class of the sound classes tag (function_221810, 0x5c bytes) */
struct s_sound_promotion_view
{
	short definition_voice_limit;
	short source_voice_limit;
	long preemption_time;
	byte unknown08[4];
	short priority;
	byte unknown0e[0xa];
	real minimum_distance;
	real maximum_distance;
	long gain_lower;
	long gain_upper;
	s_sound_class_ducking duckings[2];
	byte unknown48[0x14];
};

struct s_unknown_5c;
s_unknown_5c *function_221810(short index);

static inline s_sound_class *function_xaa8231(short class_index)
{
	return &((s_sound_globals_classes_view *)g_51ebd4)->classes[class_index];
}

static inline s_decibels decibels_interpolate(s_decibels a, s_decibels b, real t)
{
	return (b.value - a.value) * t + a.value;
}

static inline real real_decompress_angle(long value)
{
	if (value == 0)
		return 0.f;
	if (value >= 0xffff)
		return k_pi;
	return ((0xffff - value) * 0.f + value * k_pi) * (1.f / 65535.f);
}

// @retail 0x124f90
bool function_124f90(s_sound const *sound)
{
	return TEST_FIELD_BIT(sound->flag8_1) || TEST_FIELD_BIT(sound->flag8_3) || TEST_FIELD_BIT(sound->flag0a_11);
}

// @retail 0x124fc0
real sound_get_minimum_distance(s_sound const *sound, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(sound->override_minimum_distance))
		return sound->minimum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & 0x400)
		return ((s_sound_promotion_view *)function_221810(definition->promotion_index))->minimum_distance;
	return function_xaa8231(definition->class_index)->minimum_distance;
}

/* inline: callers that keep it out of line (0x21d060) then save their scratch
   registers around it, as retail does */
// @retail 0x125010
inline real sound_get_maximum_distance(s_sound const *sound, long definition_index)
{
	s_sound_definition *definition;

	if (TEST_FIELD_BIT(sound->override_maximum_distance))
		return sound->maximum_distance;
	definition = sound_definition_get(definition_index);
	if (definition->flags & 0x800)
		return ((s_sound_promotion_view *)function_221810(definition->promotion_index))->maximum_distance;
	return function_xaa8231(definition->class_index)->maximum_distance;
}

// @retail 0x125060
long function_125060(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_inner_cone_angle) ||
		TEST_FIELD_BIT(sound->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & 0x1000))
	{
		return 1;
	}
	return 0;
}

// @retail 0x1250a0
real sound_get_inner_cone_angle(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_inner_cone_angle))
		return real_decompress_angle(sound->inner_cone_angle);
	return function_xaa8231(sound_definition_get(definition_index)->class_index)->inner_cone_angle;
}

// @retail 0x125120
real sound_get_outer_cone_angle(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_outer_cone_angle))
		return real_decompress_angle(sound->outer_cone_angle);
	return function_xaa8231(sound_definition_get(definition_index)->class_index)->outer_cone_angle;
}

// @retail 0x1251a0
long sound_get_outer_cone_gain(s_sound const *sound, long definition_index)
{
	if (TEST_FIELD_BIT(sound->override_outer_cone_gain))
		return sound->outer_cone_gain;
	return function_xaa8231(sound_definition_get(definition_index)->class_index)->outer_cone_gain;
}

struct s_125262
{
    real field_0;
};

// volatile, as retail does it: the zero is stored to the stack and loaded back
// as a float, and the scale is read through its pointer at the point of use
static __forceinline long function_125262(long arg_0, long arg_1, real const volatile *arg_2)
{
    long local_0 = arg_0;
    s_125262 local_1;
    local_1.field_0 = *(real *)&local_0;
    long volatile local_2 = 0;
    real local_3 = *(real const *)&local_2;
    local_1.field_0 = (local_1.field_0 - local_3) * *arg_2 + local_3;
    local_0 = arg_1;
    local_1.field_0 += *(real *)&local_0;
    *(real *)&local_0 = local_1.field_0;
    return local_0;
}

// @retail 0x125260
long sound_definition_random_gain(s_sound_definition const *definition)
{
	s_sound_class *sound_class = function_xaa8231(definition->class_index);

	real volatile local_0 = function_x82e52f(&g_4e7408->seed, __FILE__, __LINE__);
	return function_125262(sound_class->gain_variance, sound_class->gain_base, &local_0);
}

// @retail 0x1252f0
real sound_definition_random_pitch(s_sound_definition const *definition, dword *seed)
{
	real local_0;
	s_sound_class *sound_class = function_xaa8231(definition->class_index);
	local_0 = function_259d0(seed, __FILE__, __LINE__, (real)sound_class->pitch_lower, (real)sound_class->pitch_upper);
	return local_0;
}

/* ---- the sound system's globals ---- */

struct s_4e6380;
extern s_4e6380 *g_4e6380;
extern s_record_pool *g_4e637c;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_51ebe4;

/* an environment the sound system fades between (0x1c bytes): how long it
   takes, how far it has faded in, which it is and its settings */
struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;
	real unknown0c;
	real unknown10;
	real unknown14;
	real unknown18;
};

/* a listener of the sound system (0x48 bytes) */
struct s_sound_listener
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte unknown07;
	real velocity_scale;
	vector3f forward;
	vector3f left;
	vector3f up;
	point3f position;
	vector3f velocity;
};

/* the sound system's state, as these functions read it */
struct s_sound_system_view
{
	byte unknown00[0x70];
	dword channel_bits[2];
	bool initialized;
	bool hardware_available;
	bool enabled;
	bool unknown7b;
	byte unknown7c;
	bool changing_pause;
	byte unknown7e[2];
	dword field_14_2;
	long time;
	s_sound_listener listeners[4];
	s_sound_environment environments[2];
	real elapsed_time;
	real master_fade;
	long master_fade_delay;
	vector3f master_fade_times;	/* delay, fade out and fade in, in seconds */
	long ambience_index;
	real ambience_fade;
	long previous_ambience_index;
	real previous_ambience_fade;
	short voice_count;
	short maximum_voice_count;
};

struct s_sound_channel_flags
{
	byte unknown00[3];
	byte flags;
};

/* 0x34 bytes */
struct s_sound_channel
{
	byte unknown00[0xc];
	s_sound_channel_flags state;
	byte unknown10[0x24];
};

/* sets or clears one bit of a flags word */
static inline void flags_set_bit(word *flags, long bit, bool value)
{
	if (value)
		*flags |= (word)(1 << bit);
	else
		*flags &= ~(word)(1 << bit);
}

struct s_sound_permutation;

/* 0x24 bytes */
struct s_sound_voice
{
	long sound_index;
	long driver_voice_index;
	byte definition_type;
	bool stream_reset;
	byte unknown0a;
	byte unknown0b;
	short channel_index;
	short unknown0e;
	real unknown10;
	byte unknown14[4];
	short chunk_index;
	short next_chunk_index;
	s_sound_permutation const *permutation;
	s_sound_permutation const *next_permutation;
};

struct s_sound_reference_holder
{
	byte unknown00[8];
	long reference_index;
};

/* a playing sound's reference count, in the 0x502104 array */
struct s_sound_reference
{
	byte unknown00[4];
	byte reference_count;
	byte unknown05[0xb];
};

struct s_sound_location_source
{
	byte unknown00[2];
	char type;
	char spatialization : 4;
	char unknown03 : 4;
	byte unknown04[8];
	point3f position;
	byte unknown18[0x18];
	real height;
};

struct s_sound_definition_flags
{
	byte unknown00[4];
	byte type;
	byte format;
	byte unknown06[2];
	short pitch_range_index;
	bool has_pitch_ranges;
};

struct s_sound_globals_entries_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[0xa];
		short count;
	} *pitch_ranges;
};

long g_4e6374;
s_sound_voice *g_4e6378;
void *g_502110;
s_record_pool *g_502114;
void *g_51ebd8;
void *g_51ebdc;
void *g_51ebe0;
class c_wma_codec;
extern c_wma_codec g_47f0d0;

// The codec stores the packet buffer pointer at offset 0x14.
#define g_47f0e4 (*(byte **)((byte *)&g_47f0d0 + 0x14))

void function_2186b0(void);
void function_21eae0(void);

#define SOUND_SYSTEM ((s_sound_system_view *)g_4e6380)

// @retail 0x125600
void function_125600(void)
{
	if (--g_4e6374 == 0)
	{
		function_2186b0();
		function_21eae0();
		if (g_51ebe0)
			g_51ebe0 = NULL;
		if (g_502114)
		{
			g_502114->valid = false;
			g_502114 = NULL;
		}
		if (g_502110)
			g_502110 = NULL;
		if (g_51ebd8)
			g_51ebd8 = NULL;
		if (g_51ebdc)
			g_51ebdc = NULL;
		if (g_4e6380)
			g_4e6380 = NULL;
		if (g_4e637c)
		{
			g_4e637c->valid = false;
			g_4e637c = NULL;
		}
		if (g_4e6378)
			g_4e6378 = NULL;
	}
}

// @retail 0x125a60
long sound_system_available(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
		return 1;
	return 0;
}

// @retail 0x125ef0
void sound_reference_release(s_sound_reference_holder *holder)
{
	s_sound_reference *reference = (s_sound_reference *)g_502104->data + (holder->reference_index & 0xffff);

	reference->reference_count--;
}

// @retail 0x126bd0
long function_126bd0(long definition_index)
{
	s_sound_definition_flags *definition = (s_sound_definition_flags *)g_4e3b44[definition_index & 0xffff].bytes;

	if ((definition->format == 1 && definition->type != 2) || (definition->type == 2 && g_47f0e4))
	{
		if (definition->has_pitch_ranges &&
			((s_sound_globals_entries_view *)g_51ebd4)->pitch_ranges[definition->pitch_range_index].count != 0)
		{
			return 1;
		}
	}
	return 0;
}

// NOT kept (coordinator screen, MiniMax E 11-16): a new __declspec(noinline) (reverted even with a match): `__declspec(noinline) void function_12a420(short voice_index);`; the body is main's again.
// @retail 0x1272c0
void sound_set_ambience(long ambience_index)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	if (ambience_index != sound_system->ambience_index)
	{
		if (ambience_index != NONE && ambience_index == sound_system->previous_ambience_index)
		{
			sound_system->ambience_index = sound_system->previous_ambience_index;
			sound_system->ambience_fade = sound_system->previous_ambience_fade;
			sound_system->previous_ambience_fade = 0.f;
		}
		else
		{
			sound_system->previous_ambience_index = sound_system->ambience_index;
			sound_system->ambience_index = ambience_index;
			sound_system->ambience_fade = 0.f;
			sound_system->previous_ambience_fade = 0.f;
		}
	}
}

// @retail 0x12a420
void function_12a420(short voice_index)
{
	s_sound_channel_flags *state = &((s_sound_channel *)g_51ebe4)[g_4e6378[voice_index].channel_index].state;

	state->flags |= 8;
}

// @retail 0x12abe0
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position)
{
	switch (source->type)
	{
	case 0:
		*position = source->position;
		break;
	case 1:
		position->x = source->position.x;
		position->y = source->position.y;
		position->z = SOUND_SYSTEM->listeners[listener_index].position.z;
		break;
	}
}

/* how far a sound is from a listener: none for a sound without a position,
   the square of the distance for one placed in the world (on the ground
   plane, unless the listener is out of its height range), the distance from
   the listener for one attached to it */
real magnitude3d(vector3f const *v);

// @retail 0x127e20
real sound_source_get_listener_distance(long listener_index, s_sound_location_source const *source)
{
	real result;

	switch (source->spatialization)
	{
	case 0:
		result = 0.0f;
		break;
	case 1:
	{
		s_sound_listener const *listeners = SOUND_SYSTEM->listeners;
		real dz = listeners[listener_index].position.z - source->position.z;
		s_sound_listener const *listener = &listeners[listener_index];

		switch (source->type)
		{
		case 0:
		{
			real dx = listener->position.x - source->position.x;
			real dy = listener->position.y - source->position.y;

			result = dz * dz;
			result += dy * dy;
			result += dx * dx;
			break;
		}
		case 1:
		{
			real clamped = 0.0f;

			if (!(0.0f > dz))
			{
				clamped = dz > source->height ? source->height : dz;
			}
			if (clamped == dz)
			{
				real dy = source->position.y - listener->position.y;
				real dx = source->position.x - listener->position.x;

				result = dx * dx + dy * dy;
			}
			else
			{
				result = FLT_MAX;
			}
			break;
		}
		default:
			__assume(0);
		}
		break;
	}
	default:
		result = magnitude3d((vector3f const *)&source->position);
		break;
	}
	return result;
}

// @retail 0x12af90
void sound_channel_clear(short channel_index)
{
	if (channel_index != NONE)
		SOUND_SYSTEM->channel_bits[channel_index >> 5] &= ~(1 << (channel_index & 31));
}

// @retail 0x12afc0
void bit_vector_fill(dword *vector, long count, byte value)
{
	memset(vector, value, ((count + 31) >> 5) * sizeof(dword));
}

s_record_pool *function_11cc20(long maximum_count, char const *name, long size);
void sound_cache_initialize(void);
bool looping_sound_controllers_initialize(void);
bool function_21a0c0(void);
bool sound_effects_initialize(void);
struct s_sound_voice_settings;
bool sound_voices_initialize(s_sound_voice_settings const *settings);
struct s_sound_driver_counts
{
	short channels[3];
	byte unknown06[6];
	short voices;
};
bool function_21e4b0(s_sound_driver_counts const *counts);

static __forceinline void *sound_static_allocate(long size)
{
	byte *top = (byte *)(g_510804_pool_size + g_510800_pool_base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + size;

	g_510804_pool_size += aligned_size;
	function_163ba0(&g_510808_pool_checksum, &aligned_size, sizeof(aligned_size));
	return memory;
}

static __forceinline void sound_environment_reset_1253d0(s_sound_environment *environment, real angle)
{
	environment->index = NONE;
	environment->unknown0c = 0.0f;
	environment->unknown10 = angle;
}

// Matched in a full build with stand-in SDK headers (was 3): the definition type is stored through a pointer to the
// field, so the neighbouring field stores wait for it as in retail.
// Before:
// score 3 (was 3): retail schedules the inner counter's `inc esi` after the voice's first two
// stores; ours puts it right after `inc edi`. Earlier rounds: while loop with the increment after
// those stores 3; voice index as its own statement 3; long voice index 56; word counter 5; both
// increments in the for 10; typed per-type count member 3; other store orders 3 (harness).
// Round 39: every store through the array element 3; voice reference 3; the first two stores
// through the array element ahead of the pointer 3 (they then precede `inc edi` too, which keeps
// `inc esi` beside it); index advanced after the first two stores 3, or at the end 3/3.
// Round 33 (lane 13; closure LTCG harness, base 3 = 3): definition type stored before the sound index
// 2 (the stores follow source order, `inc esi` stays after `inc edi`; not kept); `g_4e6378 + index++`
// 3; the inner counter declared before the for 3; a per-type count local used for the sum and the
// bound 49 (the bound then sits in a register); `(char)type` 3; `++i` 3.
// Round 73 (fast; the compile-only build hoists the g_4e6378 load the LTCG build reloads each pass, so
// it cannot screen this): a pointer to the per-type count for the sum and the bound 3; the voice pointer
// as `g_4e6378 + voice_index` with the index advanced in its own statement 3; a long type counter 28;
// the bound as a short member of the counts struct 3; `system->voice_count +=` 3, with the two final
// stores through system too 59 (561 bytes).
// Round 129: typed three-count array reference 3; whole count-record pointer 3; const voice pointer 3;
// short-sentinel chain 5; stream_reset beside definition_type 11; driver identifier beside sound
// identifier 8; pointer fields before short sentinels 8; definition_type after the zero bytes 5.
// Round 203 (fast, under a 0x219b40 CAVEAT; the fast baseline agreed with plain): the voice pointer declared at block scope 3; the type counter declared ahead of
// the voice index 3; a walking per-type count pointer advanced with the type 5; a long inner
// counter 40 (551 bytes); the two zero bytes as one chained store 5.
// Round 70 (lane 10, fast; a one-file LTCG harness reproduces the loop): the voice stores in a forceinline reset
// helper taking the voice pointer 3, taking the voice index 3, or with the index advanced in its own statement 3; a
// const pointer to the per-type counts for the sum and the bound 3; the counts table without const 3. Harness: probe
// locals (1-15 at the top, 1-8 in the loop) and the counts read through a pointer local move nothing.
// Round 171 (lane 4, fast): channel and secondary indices as one chained NONE store 5 (the word stores swap); both
// permutation pointers as one chained NULL store 5; the voice index declared after the bit-vector fills 9; the inner
// bound on the left of the compare 5 (`cmp [ebp], si`); the type counter declared ahead of its for 3.
// Lane 15 round 62 (fast): definition_type stored without the `(byte)` cast 3; voice_index declared before the
// system reload 3; the inner bound assembled from the count bytes 122 (607 bytes); the voice index advanced right
// after the first store 3; stream_reset stored as 0 3.
// Round 174 (m3 lane 4; one-file LTCG harness of this file with its eight callees' files and the ballast, exact at 3): the
// pool reset through the existing 0x16b790 34 (fast 34); the counts table at file scope 3, at file scope without const 3;
// the voice as `g_4e6378 + voice_index++` 3; a two-use count reference for the sum and the bound 3. Diagnostics (wrong
// values): the bound as a constant 70, read from an extern array 64, the sound index stored as 0 3, the type stored last
// 11, the voice index not advanced 62; `inc esi` stays right after `inc edi` in every one, so neither the table's aliasing
// nor the first stores' operands place it.
// Round 145 (m3 lane 8, fast under the 0x219b40 CAVEAT; the plain baseline and one plain diagnostic read 3 too): the stores from unknown0a on inside `do { } while (false)` 3; those
// stores through a forceinline clear helper taking the voice 3; the voice lookup with its first two stores in a
// forceinline helper returning the voice 3 (all three the same code); the voice as `g_4e6378[voice_index + i]` with the
// index advanced by the count after the inner loop 85 (574 bytes); the per-type loop in a forceinline helper returning
// the next voice index 54 (555 bytes). Permuter (47 tries, 600 s): best 2, the listed type-before-sound-index store
// swap, nothing else below 3. Diagnostic (wrong value): `unknown0b = (byte)i` 90; the scheduler then reorders the
// stores and each increment follows its register's last use, so the stores are not pinned to source order.
// Round 235 (m3 lane 3; one-file LTCG harness, exact at 3): `voice_count = voice_count + count` 3; the type loop as a while
// with `type++` at its end 3; `++voice_index;` as its own statement 3; the type stored before the sound index 2 (re-measured,
// match-only); the stores from unknown0a on inside a one-pass for 3, `switch (0) { case 0: }` 3, `while (true) { ... break; }` 3,
// `if (true)` 3; a label after the second store reached by a goto ahead of the loop 5; `__assume(voice != NULL)` before the
// stores, after the first or after the second 3 each. Diagnostics (wrong code, removed): two or four extra stores, or two fewer,
// leave `inc esi` right after `inc edi`; a real branch after the second store (`if (g_4e6374 == 7) voice->unknown10 = 0.0f;`) 79
// puts the inner counter's increment right after that join, ahead of the third store: retail's place. So retail's body has a
// block boundary after the first two stores that emits no code (the scheduler hoists `inc esi` only to the top of its block);
// none of the empty constructs above survive to scheduling.
// Round 113 (m3 lane 16, fast): a byte copy of the type made at the type loop's top for the store 3; the type field
// declared char 3; the per-type loop in a forceinline helper taking the voice index by pointer 3; the index advanced in
// its own statement with `++i` 3; a while loop counting before the voice lookup 3. Diagnostics (removed): an always-true
// `if (voice->sound_index == NONE)` around the later stores 3 (folded before scheduling, so a folded test leaves no block
// boundary); the inner counter renamed to sort first or last 3/3 (names do not move it); the later stores through
// `&g_4e6378[voice_index - 1]` 98 (589 bytes: the stores may alias the pool pointer, so it is reloaded). Also: the voice
// through a forceinline getter taking the index (no stores in it) 3.
// Round 101 (m3 lane 10, fast): the stores from unknown0a on under a three-case `switch (type)` with an unreachable default 3
// (folds before scheduling); the four bytes at +8 each declared `byte x : 8` 3 (same code); those four as bit-fields of one
// dword 6 (same instructions, but the three bit-field byte stores rise above both increments); the type and reset bytes as
// bit-fields of one word 3, with the type store now ahead of `inc esi` as in retail and only the sound-index store left behind
// it, but that declaration loses matched 0x128500, 0x128700 and 0x128920 (their type compares swap operands), so not kept; a
// while loop with the counter declared at the type loop, `i++` after the second store and a closing `continue` 59 (561
// bytes), and the same as a guarded do-while 59. Diagnostics (removed): the type store through a volatile cast 3 (no
// barrier); `voice->chunk_index += 1;` after the second store 41 (its `inc word ptr` is lifted above both first stores and
// `inc esi` follows it); a second sound-index store after the last one 11 (the optimizer drops the first); empty-bodied
// `if (type >= 3) { }` or `if (voice == NULL) { }` after the second store 3. So: the scheduler orders stores to distinct
// offsets of one base freely; stores into one bit-field unit form a chain, and a store with a later dependant is placed
// before `inc esi`; `inc esi` itself rises to just below the previous flag-writing instruction (`inc edi`, or a
// read-modify-write put after it). Retail therefore has both first stores carrying a later dependant (or a flag writer
// between the second and third store) at scheduling time; no plain-field form gives the sound-index store one. Later in the
// round: the two index dwords and the type/reset bytes reached as two-element arrays (diagnostic) 3, same code, so constant
// array elements do not chain; the two zero bytes cleared with a two-byte memset 87 (577 bytes: one word store, the pool
// pointer hoisted).
// Round 84 (m3 lane 2, fast; the fast baseline agreed with plain at 3): the sound index and the driver index as one
// chained NONE store, either order, 8 each (the stores then follow source order exactly); the driver index stored from
// `voice->sound_index` 3 (forwarded, same code); unknown0e stored from `(short)voice->sound_index` 70 (571 bytes,
// diagnostic); the bit-vector fills through SOUND_SYSTEM with no `system` reload 3 (same code). Re-measured: the type
// stored first 2 (only those two stores swap; `inc esi` stays right after `inc edi`), both increments in the for 10
// (`inc esi` rises to just after `or ecx, -1` and `inc edi` stays at the loop end). So the instruction that feeds the
// loop's final compare rises to just below the last flag writer before it, while the stores and `inc edi` keep source
// order: retail needs a flag writer (or a dependency) after the second store at scheduling time.
// Round 185 (m3 lane 6, fast): the ten stores in the aggregate's field order 11 (stores keep source order); the stores from
// unknown0a on in a forceinline helper taking the voice index (re-deriving the voice from the pool global) with the index
// advanced after it 3 (`inc esi` now follows the first two stores as in retail, but `inc edi` moves there with it); the
// index copied first (`short index = voice_index++;`) for the voice and that helper 107 (565 bytes, the copy takes its own
// register); the first two stores and that helper in a forceinline init helper taking (voice index, type), called with
// `voice_index++` 3 (same code as the helper form); `register` on the inner counter 3. Diagnostic (reverted, not a source
// form): a compiler memory barrier after the second store matches in the fast check, so retail behaves as if a scheduling
// fence sits there that holds `inc esi` but not `inc edi`.
// M3 lane 8 r173 (fast): all ten stores in a forceinline helper taking the voice pointer and the type 3 (same code); the voice
// set from `&g_4e6378[voice_index]` with the stores from unknown0a on in a forceinline helper taking the index, called with
// `voice_index++`, 3 (`inc edi` and `inc esi` both after the second store); the first two stores in a forceinline helper
// taking (voice index, type) ahead of `&g_4e6378[voice_index++]` for the rest 3 (the same: `inc edi` follows the second
// store). Diagnostics: round 185's helper by index re-measured 3 (as listed); that helper given `voice_index - 1` after a
// post-increment 150 (599 bytes, the voice is recomputed). Every re-derivation through the index register holds `inc edi`
// below the fence with `inc esi`; retail's fence holds only `inc esi`.
// Round 111 (m3 lane 1, fast): the stores from unknown0a on in a plain static helper (no inline keyword, so only the
// link-time inliner expands it) taking the voice 3; all ten stores in such a helper taking (voice, type) 3; one taking
// (voice index, type), called with `voice_index++`, 186 (504 bytes: kept out of line); the voice, both counters and the
// index declared C-style at the block top 3. Diagnostic (reverted at once): the later stores through an integer-cast copy
// of the voice pointer 3 (the cast folds; no alias edge from the first two stores).
// Round 102 (m3 lane 13, fast): the type and reset bytes as one word's 8-bit fields with the type stored first 3
// (the type store rises above `inc esi`, the sound-index store stays behind it; 0x128920, 0x128500, 0x128700, 0x1295e0
// lost); the inner loop as a guarded do-while ending `while (++i < count)` 3; the type byte as `(byte)(type & 0xff)` 3;
// the voice as `voice = g_4e6378; voice += voice_index++;` 3. Re-measured: the type stored first 2 (`inc esi` still
// right after `inc edi`, so the store order does not move it).
// Round 97 (m3 lane 2, fast): a redundant `if (0 < count)` guard around the inner for 65 (560 bytes, the guard stays a
// test); `register` on the voice index 3; the initializer chain's result in a named bool tested after 76 (533 bytes);
// the first two stores through a reference bound to the voice element 3; the stores from unknown0a on as a forceinline
// member of the voice aggregate 3 (same code; 0x128500/0x128700/0x128920 unchanged); the voice as a const reference bound
// to the pointer temporary 11 (both increments sink below the stores), the same temporary used for only the first store,
// the first two or the stores from unknown0a on 11 each (any such temporary changes the store schedule of the whole body).
// Round 118 (m3 lane 10, fast with 0x128500/0x128700/0x128920, all matched): the type stored before the sound index
// with the voice index advanced after both stores 2 (re-measure: only the two stores swap, `inc esi` stays right after
// `inc edi`); channel and 0e as one chained NONE store (0e first) 3; `short type; for (type = 0; ...)` 3; a `byte` type
// counter 7 (`xor dl, dl`); the voice index declared before the system reload 3.
// Round 185 (m3 lane 8, fast; control 3): the per-type voice counts declared as a short array member (no
// pointer cast at the sum and the bound) 3; all ten stores through a reference bound to the voice element 3; the
// voice index advanced after all ten stores 3, after the second store 3; the inner loop as a while with the counter
// step at its end 3 (`inc esi` stays right after `inc edi` in every one).
// Round 181 (m3 lane 7, fast): `__assume(type < 3)` after the second store 3 (folded before scheduling); the first two
// stores as one comma statement 3; a `word` voice index 4 (`movzx`); the type loop as a do-while ending `while (++type <
// 3)` 3. Diagnostic: `__assume(i < count)` after the second store 83 (575 bytes).
// @retail 0x1253d0
void function_1253d0(void)
{
	static s_sound_driver_counts const counts = { {40, 41, 1}, {36, 0, 36, 0, 1, 0}, 51 };
	if (g_4e6374 == 0)
	{
		s_sound_system_view *system = (s_sound_system_view *)sound_static_allocate(0x20c);
		memset(system, 0, 0x20c);
		g_4e6380 = (s_4e6380 *)system;
		system->hardware_available = true;
		system->changing_pause = false;
		sound_cache_initialize();
		sound_environment_reset_1253d0(&SOUND_SYSTEM->environments[0], 2.0f * k_pi);
		sound_environment_reset_1253d0(&SOUND_SYSTEM->environments[1], 0.0f);
		g_4e637c = function_11cc20(0x180, "sound sources", 0xbc);
		g_4e6378 = (s_sound_voice *)sound_static_allocate(0x1200);
		if (g_4e637c && g_4e6378)
		{
			g_4e637c->valid = true;
			record_pool_release_all(g_4e637c);
			memset(g_4e6378, 0, 0x1200);
			if (looping_sound_controllers_initialize() && function_21a0c0() &&
				sound_effects_initialize() && sound_voices_initialize((s_sound_voice_settings const *)&counts) &&
				function_21e4b0(&counts))
			{
				system = SOUND_SYSTEM;
				short voice_index = 0;
				bit_vector_fill((dword *)((byte *)system + 0x60), 0x80, 0);
				bit_vector_fill(system->channel_bits, 0x40, 0);
				for (short type = 0; type < 3; type++)
				{
					SOUND_SYSTEM->voice_count += ((short const *)counts.unknown06)[type];
					for (short i = 0; i < ((short const *)counts.unknown06)[type]; i++)
					{
						s_sound_voice *voice = &g_4e6378[voice_index++];
						voice->sound_index = NONE;
						byte *definition_type = &voice->definition_type;
						*definition_type = (byte)type;
						voice->unknown0a = 0;
						voice->unknown0b = 0;
						voice->channel_index = NONE;
						voice->unknown0e = NONE;
						voice->driver_voice_index = NONE;
						voice->permutation = NULL;
						voice->next_permutation = NULL;
						voice->stream_reset = false;
					}
				}
				SOUND_SYSTEM->maximum_voice_count = 0x33;
				SOUND_SYSTEM->initialized = true;
			}
		}
	}
	g_4e6374++;
}

struct s_sound_promotion_flags
{
	byte unknown00[0xa];
	word disabled : 1;
	word unknown0a : 15;
};

struct s_sound_globals_tables_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[8];
		short first_permutation;
		short count;
	} *pitch_ranges;
	byte unknown28[4];
	struct
	{
		byte unknown00[0xc];
		short first_chunk;
		byte unknown0e[2];
	} *permutations;
	byte unknown30[0x14];
	struct
	{
		byte unknown00[8];
		long reference_index;
	} *chunks;
};

struct s_sound_system_channels_view
{
	dword free_bits[2];
	byte unknown08[0x38];
	long first_channel[3];
	long last_channel[3];
	dword available_bits[2];
	dword streaming_bits[2];
	byte unknown68[8];
	dword used_bits[2];
	byte unknown78[0x192];
	short channel_count;
};

// @retail 0x126960
void function_126960(s_sound_playback *sound)
{
	if (TEST_FIELD_BIT(sound->holds_reference))
	{
		long arg_58ecd0 = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		long permutation = ((s_sound_globals_tables_view *)g_51ebd4)->pitch_ranges[arg_58ecd0].first_permutation + sound->permutation_index;
		long chunk = ((s_sound_globals_tables_view *)g_51ebd4)->permutations[permutation].first_chunk + sound->chunk_index;
		s_sound_reference *reference = (s_sound_reference *)g_502104->data + (((s_sound_globals_tables_view *)g_51ebd4)->chunks[chunk].reference_index & 0xffff);

		reference->reference_count--;
		sound->holds_reference = false;
	}
}

// @retail 0x129fe0
bool sound_voice_promotion_enabled(short voice_index)
{
	bool result = true;
	s_sound_voice *local_0 = g_4e6378 + voice_index;
	long sound_index = *(long const volatile *)&local_0->sound_index;

	if (sound_index != NONE)
	{
		s_sound_playback *sound = (s_sound_playback *)g_4e637c->data + (sound_index & 0xffff);
		char promotion_index = sound_definition_get(sound->definition_index)->promotion_index;

		if ((promotion_index < 0 ? 0 : (promotion_index > 0x35 ? 0x35 : promotion_index)) == promotion_index)
		{
			short const &argument = promotion_index;
			result = !TEST_FIELD_BIT(((s_sound_promotion_flags *)function_221810(argument))->disabled);
		}
	}
	return result;
}

static inline bool bit_test_12af10(dword const *bits, long index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

// @retail 0x12af10
short sound_channel_allocate(void)
{
	short channel_count = ((s_sound_system_channels_view *)g_4e6380)->channel_count;
	short result = NONE;

	for (short i = 0; i < channel_count; i++)
	{
		if (bit_test_12af10(((s_sound_system_channels_view *)g_4e6380)->available_bits, i) &&
			!bit_test_12af10(((s_sound_system_channels_view *)g_4e6380)->used_bits, i))
		{
			((s_sound_system_channels_view *)g_4e6380)->used_bits[i >> 5] |= 1 << (i & 31);
			result = i;
			break;
		}
	}
	return result;
}

/* the sound driver's streams, one per channel (g_51ebe4) */
struct s_sound_driver_streams_view
{
	byte unknown00[0xc];
	s_sound_stream streams[1];
};

#define SOUND_DRIVER_STREAMS ((s_sound_driver_streams_view *)g_51ebe4)

/* a permutation of a pitch range (16 bytes) */
struct s_sound_permutation
{
	byte unknown00[4];
	char gain;	/* decibels added to the playing sound's gain */
	byte unknown05[7];
	short first_chunk;
	short chunk_count;
};

/* the tables of the sound globals, as the chunk lookups read them */
struct s_sound_globals_chunks_view
{
	byte unknown00[0x24];
	struct
	{
		byte unknown00[8];
		short first_permutation;
		short count;
	} *pitch_ranges;
	byte unknown28[4];
	s_sound_permutation *permutations;
	byte unknown30[0x14];
	s_sound_chunk *chunks;
};

#define SOUND_GLOBALS_CHUNKS ((s_sound_globals_chunks_view *)g_51ebd4)

/* what the sound cache request (function_218850) returns */
union s_sound_cache_request_result
{
	dword value;
	struct
	{
		dword loading : 1;
		dword loaded : 1;
		dword locked : 1;
		dword unknown03 : 29;
	};
};

/* requests the first chunk of a sound's first permutation */
// @retail 0x125f10
void sound_definition_request_first_chunk(long definition_index)
{
	if (definition_index != NONE)
	{
		s_sound_definition *definition = sound_definition_get(definition_index);

		if (definition->pitch_range_count)
		{
			if (SOUND_GLOBALS_CHUNKS->pitch_ranges[definition->pitch_range_base].count != 0)
			{
				long permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[definition->pitch_range_base].first_permutation;
				long chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk;

				function_218850(definition_index, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 2);
			}
		}
	}
}

// @retail 0x1268e0
void sound_playback_acquire_reference(s_sound_playback *sound)
{
	if (!TEST_FIELD_BIT(sound->holds_reference))
	{
		s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
		long arg_58ecd0;
		long permutation;
		long chunk;

		flags->holds_reference = true;
		arg_58ecd0 = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
		permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[arg_58ecd0].first_permutation + sound->permutation_index;
		chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk + sound->chunk_index;
		function_218850(NONE, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 4);
	}
}

// @retail 0x1286b0
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index, short chunk_index)
{
	s_sound_playback *sound = (s_sound_playback *)g_4e637c->data + (sound_index & 0xffff);

	function_126960(sound);
	sound->definition_index = definition_index;
	sound->pitch_range_index = pitch_range_index;
	sound->permutation_index = permutation_index;
	sound->chunk_index = chunk_index;
}

/* queues a chunk on a voice's stream: the first one, or the one after it */
// @retail 0x129f20
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index)
{
	s_sound_voice *voice = &g_4e6378[voice_index];
	s_sound_chunk *chunks = SOUND_GLOBALS_CHUNKS->chunks;
	s_sound_chunk *chunk = &chunks[permutation->first_chunk + chunk_index];

	if (voice->next_permutation)
	{
		s_sound_chunk *next_chunk = &chunks[voice->next_permutation->first_chunk + voice->next_chunk_index];
		s_sound_cache_entry *entry = SOUND_CACHE_ENTRY(next_chunk->cache_index);

		entry->lock_count--;
		voice->next_chunk_index = NONE;
	}
	sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], chunk);
	function_218850(NONE, chunk, 4);
	if (voice->permutation)
	{
		voice->next_chunk_index = chunk_index;
		voice->next_permutation = permutation;
	}
	else
	{
		voice->chunk_index = chunk_index;
		voice->permutation = permutation;
		voice->unknown10 = 0.0f;
	}
}

// @retail 0x12a060
void sound_voice_reset_stream(short voice_index)
{
	s_sound_voice *voice = &g_4e6378[voice_index];

	if (voice->channel_index != NONE && !voice->stream_reset && sound_voice_promotion_enabled(voice_index))
	{
		sound_stream_reset(&SOUND_DRIVER_STREAMS->streams[voice->channel_index]);
		voice->stream_reset = true;
	}
}

long sound_format_duration_to_bytes(long encoding, long compression, long arg_da1d74, real duration);
long sound_permutation_chunks_size(long chunk_count, s_sound_permutation const *permutation);
void function_21f5d0(long channel_index, long offset);

/* restarts a voice's reset stream where it had played to: its position in
   the current chunk and its chunks queued again */
// @retail 0x12a0b0
void sound_voice_restart_stream(short voice_index)
{
	s_sound_voice *voice = &g_4e6378[voice_index];

	if (voice->channel_index != NONE && voice->stream_reset)
	{
		if (voice->permutation)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			long offset = sound_format_duration_to_bytes((char)definition->format, (char)definition->type, (char)definition->unknown03, voice->unknown10);

			offset -= sound_permutation_chunks_size(voice->chunk_index, voice->permutation);
			function_21f5d0(voice->channel_index, offset);
			sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], &SOUND_GLOBALS_CHUNKS->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			if (voice->next_permutation)
				sound_stream_add_chunk(&SOUND_DRIVER_STREAMS->streams[voice->channel_index], &SOUND_GLOBALS_CHUNKS->chunks[voice->next_permutation->first_chunk + voice->next_chunk_index]);
		}
		voice->stream_reset = false;
	}
}

struct s_permutation_group;
long function_219290(s_permutation_group *group, short index);
real function_21f650(long channel_index, long mode);

/* moves a voice on to its queued chunk once its stream has played the
   current one, and advances its play time */
// @retail 0x12a450
void sound_voice_update_chunks(short voice_index)
{
	s_sound_voice *voice = &g_4e6378[voice_index];

	if (voice->channel_index != NONE && !voice->stream_reset && voice->permutation)
	{
		short queued = SOUND_DRIVER_STREAMS->streams[voice->channel_index].state;

		if (voice->next_permutation && queued < 3)
		{
			s_sound_globals_chunks_view *tables = SOUND_GLOBALS_CHUNKS;
			s_sound_chunk *chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			s_sound_cache_request_result result;

			sound_reference_release((s_sound_reference_holder *)chunk);
			if ((short)function_219290((s_permutation_group *)voice->permutation, voice->chunk_index) == NONE)
				voice->unknown10 = 0.0f;
			voice->permutation = voice->next_permutation;
			voice->chunk_index = voice->next_chunk_index;
			voice->next_permutation = NULL;
			voice->next_chunk_index = NONE;
			chunk = &tables->chunks[voice->permutation->first_chunk + voice->chunk_index];
			result.value = function_218850(NONE, chunk, 0);
			if (!TEST_FIELD_BIT(result.loaded))
				queued = 0;
		}
		if (voice->permutation && queued < 2)
		{
			sound_reference_release((s_sound_reference_holder *)&SOUND_GLOBALS_CHUNKS->chunks[voice->permutation->first_chunk + voice->chunk_index]);
			voice->permutation = NULL;
			voice->chunk_index = NONE;
		}
		if (SOUND_DRIVER_STREAMS->streams[voice->channel_index].state > 0)
		{
			s_sound_playback *sound = (s_sound_playback *)g_4e637c->data + (voice->sound_index & 0xffff);
			s_sound_definition *definition = sound_definition_get(sound->definition_index);

			voice->unknown10 += function_21f650(voice->channel_index, (char)definition->unknown03) * SOUND_SYSTEM->elapsed_time;
		}
	}
}

/* the sound mix tag the globals name (0x14), as the sound system reads it */
struct s_globals_sound_view
{
	byte unknown00[0x14];
	long sound_mix_index;
};

struct s_sound_mix_view
{
	byte unknown00[0x18];
	dword levels_a[2];
	dword levels_b[2];
	byte settings[0x20];
	vector3f unknown48;
};

void __stdcall function_21f6d0(dword const *levels_a, dword const *levels_b, void const *settings);

/* applies the globals' sound mix to the sound driver */
// @retail 0x125df0
void sound_mix_apply(void)
{
	s_tag_header_globals *globals = g_4e034c;
	s_globals_sound_view *header = (s_globals_sound_view *)(globals->header ? globals->header_alt : NULL);
	long sound_mix_index = header->sound_mix_index;

	if (sound_mix_index != NONE)
	{
		s_sound_mix_view *sound_mix = (s_sound_mix_view *)g_4e3b44[sound_mix_index & 0xffff].bytes;

		function_21f6d0(sound_mix->levels_a, sound_mix->levels_b, sound_mix->settings);
		SOUND_SYSTEM->master_fade_times.i = sound_mix->unknown48.i;
		SOUND_SYSTEM->master_fade_times.j = sound_mix->unknown48.j;
		SOUND_SYSTEM->master_fade_times.k = sound_mix->unknown48.k;
	}
}

/* moves every voice on to its queued chunk */
// @retail 0x1290d0
void sound_voices_update_chunks(void)
{
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
		sound_voice_update_chunks(i);
}

void sound_voice_release(long voice_index);

/* frees a voice: unlocks its chunks, flushes its stream and releases its
   driver voice */
// @retail 0x12a5d0
void sound_voice_free(short voice_index)
{
	s_sound_voice *voice = &g_4e6378[voice_index];
	s_sound_chunk *chunks;
	s_sound_cache_entry *entry;

	voice->sound_index = NONE;
	if (voice->next_permutation)
	{
		chunks = SOUND_GLOBALS_CHUNKS->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->next_permutation->first_chunk + voice->next_chunk_index].cache_index);
		entry->lock_count--;
		voice->next_permutation = NULL;
	}
	if (voice->permutation)
	{
		chunks = SOUND_GLOBALS_CHUNKS->chunks;
		entry = SOUND_CACHE_ENTRY(chunks[voice->permutation->first_chunk + voice->chunk_index].cache_index);
		entry->lock_count--;
		voice->permutation = NULL;
	}
	if (voice->channel_index != NONE)
	{
		short channel_index;

		sound_stream_flush(&SOUND_DRIVER_STREAMS->streams[voice->channel_index]);
		channel_index = voice->channel_index;
		((s_sound_system_channels_view *)g_4e6380)->streaming_bits[channel_index >> 5] &= ~(1 << (channel_index & 31));
	}
	if (voice->driver_voice_index != NONE)
		sound_voice_release(voice->driver_voice_index);
	voice->unknown0a = 0;
	voice->unknown0b = 0;
	voice->stream_reset = false;
	voice->channel_index = NONE;
	voice->unknown0e = NONE;
	voice->driver_voice_index = NONE;
}

/* ---- how often a sound may start (the sound globals' rate limits) ---- */

/* advances a sound's rate limit to the current time; true while the sound
   must not start */
// @retail 0x126ec0
long sound_definition_rate_limited(long definition_index, long *stage_index)
{
	long result = 0;
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_rate_limit *limit = sound_rate_limit_get(definition->rate_limit_index);
	long i = 0;

	if (limit)
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		long elapsed;

		if (limit->end_time <= sound_system->time)
		{
			limit->field_0 = NONE;
			limit->end_time = 0;
		}
		elapsed = sound_system->time - limit->field_14_2;
		for (i = 0; i < limit->counter_count; i++)
		{
			long *counter = &limit->counters[i];

			*counter -= elapsed;
			*counter = *counter < 0 ? 0 : *counter;
		}
		for (i = 0; i < limit->stage_count; i++)
		{
			long *counter = &limit->counters[i];
			s_sound_rate_limit_stage *stage = &limit->stages[i];

			*counter += stage->increment;
			if (stage->count <= 0 || *counter < stage->threshold || i >= limit->stage_count - 1)
				break;
			*counter = 0;
		}
		*stage_index = i;
		result = i <= limit->field_0 && sound_system->time < limit->end_time;
		if (i >= limit->field_0 && !result)
		{
			limit->field_0 = i;
			limit->end_time = (long)(limit->stages[i].duration * 1000.0f + sound_system->time);
		}
		limit->field_14_2 = sound_system->time;
	}
	else
	{
		*stage_index = NONE;
	}
	return result;
}

/* asks a playing sound's source where it is; a sound whose source is gone
   keeps playing only while it may be heard */

/* the third caller of 0x127f10, 0x21d5a0 (sound effects, not decompiled
   yet), passes the flags as the address of a local: retail passes them on
   the stack and the source in edi */
// @retail 0x127f10
bool sound_playback_update_source(long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	long definition_index = sound->definition_index;
	bool result = true;
	s_sound_definition *definition = sound_definition_get(definition_index);

	if (source)
	{
		if (source->update(sound->object_index, definition_index, &sound->marker, &sound->location))
			return true;
		if (!((1 << SOUND_PLAYBACK_GET(sound_index)->state) & 0x1e) &&
			!function_124f90((s_sound const *)function_221810(definition->promotion_index)))
		{
			result = true;
			flags->source_updated = true;
		}
		else
		{
			result = false;
			flags->source_updated = true;
		}
	}
	return result;
}
static __forceinline bool function_127fc1(long arg_0, s_sound_playback *arg_1, s_sound_playback_flags *arg_2)
{
    bool local_1 = true;
    s_sound_source_callbacks const *local_0 = arg_1->source;
    if (local_0 && local_0->update && (arg_1->start_time < SOUND_SYSTEM->time || SOUND_SYSTEM->unknown7b))
        local_1 = sound_playback_update_source(arg_0, local_0, arg_2);
    return local_1;
}

// @retail 0x127fc0
bool sound_playback_update_location(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
	bool result = true;
	if (!TEST_FIELD_BIT(flags->flag0) && !TEST_FIELD_BIT(flags->source_updated))
		result = function_127fc1(sound_index, sound, flags);
	return result;
}

/* ---- gains in decibels, held as real bits ---- */

long sound_definition_gain_lower(s_sound_definition const *definition);
long sound_definition_gain_upper(s_sound_definition const *definition);
real function_2195f0(real decibels);
long function_2197f0(real gain);

/* a sound class's gain in decibels: its fade, ducked by the current and the
   previous ambience */
// Matched via s_decibels::operator+(s_decibels const &) and uniform 1.0f > t ternaries.
// @retail 0x127010
long function_127010(short class_index)
{
	s_decibels gain = g_502118[class_index].current;

	if ((byte)~g_502118[class_index].flags & 1)
	{
		s_sound_promotion_view *sound_class = (s_sound_promotion_view *)function_221810(class_index);
		s_sound_system_view *sound_system = SOUND_SYSTEM;

		if (sound_system->previous_ambience_index != NONE && sound_system->ambience_index == sound_system->previous_ambience_index)
		{
			real elapsed = sound_system->ambience_fade - sound_system->previous_ambience_fade;
			s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

			if (elapsed > ducking->hold_time)
			{
				if (ducking->fade_in_time >= 0.001f)
				{
					if (ducking->fade_out_time >= 0.001f && ducking->fade_out_time + ducking->hold_time > elapsed)
					{
						real overlap = ducking->fade_out_time * ((elapsed - ducking->hold_time) / ducking->fade_in_time);
						real t = 1.0f > (sound_system->ambience_fade - elapsed + overlap) / ducking->fade_in_time
							? (sound_system->ambience_fade - elapsed + overlap) / ducking->fade_in_time
							: 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
					}
					else
					{
						real time = (sound_system->ambience_fade - elapsed) / ducking->fade_in_time;
						real t = 1.0f > time ? time : 1.0f;

						gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
					}
				}
			}
			else
			{
				gain = gain + ducking->gain;
			}
		}
		else
		{
			if (sound_system->previous_ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->previous_ambience_index];

				if (ducking->fade_out_time >= 0.001f)
				{
					real time = sound_system->previous_ambience_fade - ducking->hold_time / ducking->fade_out_time;
					real t = 0.0f > time ? 0.0f : (time > 1.0f ? 1.0f : time);

					gain = gain + decibels_interpolate(ducking->gain, s_decibels(0ul), t);
				}
			}
			if (sound_system->ambience_index != NONE)
			{
				s_sound_class_ducking *ducking = &sound_class->duckings[sound_system->ambience_index];

				if (ducking->fade_in_time >= 0.001f)
				{
					real time = sound_system->ambience_fade / ducking->fade_in_time;
					real t = 1.0f > time ? time : 1.0f;

					gain = gain + decibels_interpolate(s_decibels(0ul), ducking->gain, t);
				}
			}
		}
	}
	return *(long *)&gain;
}

/* decibels_add on the values in place: retail reads both operands where they are */
static inline long decibels_sum(long const &a, long const &b)
{
	real result = *(real const *)&a + *(real const *)&b;

	return *(long *)&result;
}

/* a sound's gain in decibels: between its definition's bounds, with its
   class's and the caller's */
inline long function_1251e0(void const *definition_pointer, long gain, real interpolation);
// @retail 0x1251e0
long function_1251e0(void const *definition_pointer, long gain, real interpolation)
{
	s_sound_definition const *definition = (s_sound_definition const *)definition_pointer;
	long upper_decibels = sound_definition_gain_upper(definition);
	long lower_decibels = sound_definition_gain_lower(definition);
	real lower = function_2195f0(*(real *)&lower_decibels);
	real upper = function_2195f0(*(real *)&upper_decibels);
	long interpolated_decibels = function_2197f0((upper - lower) * interpolation + lower);
	long class_gain = function_127010(definition->promotion_index);

	s_decibels sum = *(s_decibels *)&interpolated_decibels + (*(s_decibels *)&class_gain + *(s_decibels *)&gain);

	return *(long *)&sum;
}

/* requests the chunk a playing sound is at; true once it is loaded. Retail
   keeps the sound on the stack (ret 4): its address is taken */
struct s_looping_track_sound;

// @retail 0x125e60
long __stdcall function_125e60(s_looping_track_sound *track)
{
	s_looping_track_sound *const *reference = &track;
	s_sound_playback *sound = (s_sound_playback *)*reference;
	long arg_58ecd0 = sound_definition_get(sound->definition_index)->pitch_range_base + sound->pitch_range_index;
	long permutation = SOUND_GLOBALS_CHUNKS->pitch_ranges[arg_58ecd0].first_permutation + sound->permutation_index;
	long chunk = SOUND_GLOBALS_CHUNKS->permutations[permutation].first_chunk + sound->chunk_index;
	s_sound_cache_request_result result;

	result.value = function_218850(sound->definition_index, &SOUND_GLOBALS_CHUNKS->chunks[chunk], 2);
	if (result.value & 3)
		sound_playback_acquire_reference(sound);
	return result.loaded;
}

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))

real function_12aff0(real a, real b, real c, bool flag);

/* how loud a sound is at a distance: 1 inside its minimum distance, falling
   off with the distance and to nothing at its maximum distance */
// @retail 0x12ac20
real sound_get_distance_gain(long definition_index, s_sound const *sound, real distance)
{
	real minimum_distance;
	real maximum_distance;
	real gain;

	/* the getter is expanded inline for the test and called for the value */
	if (sound_get_minimum_distance(sound, definition_index) > 0.001f)
	{
#pragma inline_depth(0)
		minimum_distance = sound_get_minimum_distance(sound, definition_index);
#pragma inline_depth()
	}
	else
	{
		minimum_distance = 0.001f;
	}
	maximum_distance = sound_get_maximum_distance(sound, definition_index);

	gain = function_12aff0(maximum_distance, minimum_distance, distance, false);

	return (minimum_distance / MAXIMUM(minimum_distance, distance)) * gain;
}

real function_30bf0(vector3f *vector);
real function_11cf50(vector3f const *a, vector3f const *b);

// @retail 0x12ad30
real function_12ad30(s_sound const *sound, vector3f const *offset, long definition_index, vector3f const *direction)
{
	real distance_gain = sound_get_distance_gain(definition_index, sound, (real)sqrt(length_sq3f(offset)));
	real cone_gain = 1.0f;
	if ((TEST_FIELD_BIT(sound->override_inner_cone_angle) || TEST_FIELD_BIT(sound->override_outer_cone_angle) ||
		!(sound_definition_get(definition_index)->flags & 0x1000)) &&
		!(fabs(distance_gain) < 0.0001f) &&
		offset->j * offset->j + offset->k * offset->k + offset->i * offset->i >= 0.001f * 0.001f)
	{
		vector3f reverse = *offset;
		reverse.i = 0.0f - reverse.i;
		reverse.j = 0.0f - reverse.j;
		reverse.k = 0.0f - reverse.k;
		if (function_30bf0(&reverse) > 0.0f)
		{
			long gain = sound_get_outer_cone_gain(sound, definition_index);
			/* the angle between the two is symmetric; the direction goes first */
			real angle = function_11cf50(direction, &reverse);
			real outer = sound_get_outer_cone_angle(sound, definition_index);
			real inner = sound_get_inner_cone_angle(sound, definition_index);
			real fraction = function_12aff0(inner, outer, angle, true);
			cone_gain = (function_2195f0(*(real *)&gain) - 1.0f) * fraction + 1.0f;
		}
	}
	real result = cone_gain * distance_gain;
	if ((bool)((*(word const *)sound >> 9) & 1))
		result = 1.0f - result;
	return result;
}

/* a looping sound's controller (g_51ebd8, unknown_12a1b0.cpp), as a
   playing sound's deletion reads it (0x1c bytes): deleting a synchronized
   sound counts it down and clears the controller's playback flag */
struct s_sound_controller_view
{
	byte unknown00[3];
	byte synch_count : 7;
	byte synch_playback : 1;
	long unknown04;
	byte unknown08[0x14];
};

void looping_sound_controller_release(long index);

/* deletes a playing sound, letting go of its looping sound's controller */
#pragma inline_depth(0)
// @retail 0x127390
void sound_playback_delete(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	if (sound->effect_index != NONE)
	{
		s_sound_controller_view *controller = (s_sound_controller_view *)((s_record_pool *)g_51ebd8)->data + (sound->effect_index & 0xffff);
		if (sound->unknown03 == NONE && controller->unknown04 != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
		looping_sound_controller_release(sound->effect_index);
	}
	record_pool_release(g_4e637c, sound_index);
}
#pragma inline_depth(255)

/* stops a playing sound: frees its voice, lets go of its chunk, tells its
   source why it stopped and deletes it */
__declspec(noinline) void __stdcall function_127320(long sound_index, long reason);
// @retail 0x127320
void __stdcall function_127320(long sound_index, long reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);

	if (sound->value_ac != NONE)
	{
		sound_voice_free(sound->value_ac);
		sound->value_ac = NONE;
	}
	function_126960(sound);
	if (sound->source && sound->source->stop)
		sound->source->stop(sound->object_index, sound_index, reason);
	sound_playback_delete(sound_index);
}

static inline short sound_definition_priority(s_sound_definition const *definition)
{
	return ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->priority;
}

/* whether a playing sound should give way to another: the other's class has
   a higher priority, or the same sound plays it louder, or this one is
   farther than a distance */
// @retail 0x128b90
bool function_128b90(long other_index, long sound_index, real distance)
{
	s_sound_playback *other = SOUND_PLAYBACK_GET(other_index);
	s_sound_definition *other_definition = sound_definition_get(other->definition_index);
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	long other_priority = sound_definition_priority(other_definition);
	long priority = sound_definition_priority(definition);

	return other_priority > priority ||
		other_priority == priority &&
		(other->definition_index == sound->definition_index ?
			other->value_a0 > sound->value_a0 || other->value_a0 == sound->value_a0 &&
				sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location) > distance :
			sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location) > distance);
}

/* finds a voice for a playing sound: a free one of its definition's type,
   or the one whose sound should give way to it the most (reason 9) */
// @retail 0x128920
short sound_voice_find(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	short result = NONE;
	long result_sound_index = NONE;
	real result_distance;
	real distance = sound_source_get_listener_distance(sound->listener_index, (s_sound_location_source const *)&sound->location);

	*reason = 0;
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		s_sound_voice *voice = &g_4e6378[i];

		if (definition->type == voice->definition_type)
		{
			if (voice->sound_index == NONE)
			{
				result = i;
				break;
			}
			if (function_128b90(sound_index, voice->sound_index, distance) &&
				(result == NONE || function_128b90(result_sound_index, voice->sound_index, result_distance)))
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

				*reason = 9;
				result_sound_index = voice->sound_index;
				result = i;
				result_distance = sound_source_get_listener_distance(other->listener_index, (s_sound_location_source const *)&other->location);
			}
		}
	}
	return result;
}


/* a gain in decibels between two gains in decibels (real bits), along a
   curve: linear in gain, or its power */
static __forceinline long sound_gain_interpolate_linear(real t)
{
	real fraction = t;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > t)
		fraction = 0.0f;
	else if (t > 1.0f)
		fraction = 1.0f;
	lower_decibels = 0xc2800000;
	upper_decibels = 0;
	lower = function_2195f0(*(real *)&lower_decibels);
	upper = function_2195f0(*(real *)&upper_decibels);
	return function_2197f0((upper - lower) * fraction + lower);
}

static __forceinline long sound_gain_interpolate_power(real t)
{
	real fraction = t;
	long lower_decibels;
	long upper_decibels;
	real lower;
	real upper;

	if (0.0f > t)
		fraction = 0.0f;
	else if (t > 1.0f)
		fraction = 1.0f;
	lower_decibels = 0xc2800000;
	upper_decibels = 0;
	lower = function_2195f0(*(real *)&lower_decibels);
	upper = function_2195f0(*(real *)&upper_decibels);
	if (upper > lower)
		fraction = (real)sqrt(fraction);
	else
		fraction = 1.0f - (real)sqrt(1.0f - fraction);
	return function_2197f0((upper - lower) * fraction + lower);
}

/* the gain in decibels of a value within a range, along a curve; a negative
   range runs the other way */
// @retail 0x12a6d0
long function_12a6d0(short curve, real value, real range)
{
	real t = (real)fabs(value / range);
	long result;

	t = PIN(t, 0.0f, 1.0f);
	if (0.0f > range)
		t = 1.0f - t;
	switch (curve)
	{
	case 0:
		result = sound_gain_interpolate_linear(t);
		break;
	case 1:
		result = sound_gain_interpolate_power(t);
		break;
	}
	return result;
}

real function_12aff0(real a, real b, real c, bool flag);

/* a gain in decibels (real bits) pinned to [-64, 0] */
static inline long decibels_pin(long decibels)
{
	long result;

	if (*(real *)&decibels < -64.0f)
		result = 0xc2800000;
	else if (*(real *)&decibels > 0.0f)
		result = 0;
	else
		result = decibels;
	return result;
}

/* the ends of a fade in decibels: full, and silence */
long g_440c48 = 0;
long g_440c4c = 0xc2800000;

/* a playing sound's fade in decibels: from its fade gain to silence or from
   silence to it, between its fade's start and end times */
// @retail 0x12a810
long function_12a810(long sound_index)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	long result = 0;

	if (TEST_FIELD_BIT(sound->fading))
	{
		s_sound_system_view *sound_system = SOUND_SYSTEM;
		long start;
		long end;
		long latest;
		real t;

		if (sound->fade_start_time == NONE || sound->fade_end_time == NONE)
		{
			sound->fade_start_time += sound_system->time + 1;
			sound->fade_end_time += sound_system->time + 1;
		}
		start = sound->fade_start_time;
		end = sound->fade_end_time;
		latest = start > end ? start : end;
		t = function_12aff0((real)(start - latest), (real)(end - latest), (real)(sound_system->time - latest), start < end);
		{
			long lower = *(start < end ? &sound->fade_gain : &g_440c4c);
			long upper = *(start >= end ? &sound->fade_gain : &g_440c48);

			switch (sound->fade_curve)
			{
			case 0:
			{
				real lower_gain = function_2195f0(*(real *)&lower);
				real upper_gain = function_2195f0(*(real *)&upper);

				result = function_2197f0((upper_gain - lower_gain) * t + lower_gain);
				break;
			}
			case 1:
			{
				real lower_gain = function_2195f0(*(real *)&lower);
				real upper_gain = function_2195f0(*(real *)&upper);
				real fraction;

				if (upper_gain > lower_gain)
					fraction = (real)sqrt(t);
				else
					fraction = 1.0f - (real)sqrt(1.0f - t);
				result = function_2197f0((upper_gain - lower_gain) * fraction + lower_gain);
				break;
			}
			}
		}
		result = decibels_pin(result);
	}
	return result;
}

/* fades a playing sound out over 300 ms from where its fade is, after
   telling its source it is going */
void function_0bfe40(word *flags, long bit, bool value);

// @retail 0x126360
void function_126360(long sound_index)
{
	if (datum_get_inlined(g_4e637c, sound_index))
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);

		if (sound->state == 0)
		{
			if (sound->source && sound->source->detach)
				sound->source->detach(sound->object_index, sound_index);
			sound = SOUND_PLAYBACK_GET(sound_index);
			sound->fade_gain = function_12a810(sound_index);
			sound->fade_curve = 0;
			sound->fade_start_time = 300;
			sound->fade_end_time = NONE;
			function_0bfe40(&sound->flags, 7, true);
		}
	}
}

/* fades one playing sound in and another out over a duration in seconds,
   along a curve */
// @retail 0x126df0
void function_126df0(short curve, long fade_in_index, long fade_out_index, real duration)
{
	if (fade_in_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_in_index);

		if (TEST_FIELD_BIT(sound->fading))
			sound->fade_gain = function_12a810(fade_in_index);
		else
			sound->fade_gain = 0xc2800000;
		sound->fade_curve = curve;
		sound->fade_start_time = NONE;
		sound->fade_end_time = (long)(duration * 1000.0f);
		function_0bfe40(&sound->flags, 7, true);
	}
	if (fade_out_index != NONE)
	{
		s_sound_playback *sound = SOUND_PLAYBACK_GET(fade_out_index);

		sound->fade_gain = function_12a810(fade_out_index);
		sound->fade_curve = curve;
		sound->fade_start_time = (long)(duration * 1000.0f);
		sound->fade_end_time = NONE;
		function_0bfe40(&sound->flags, 7, true);
	}
}

/* which of a sound's voices to take over for another sound: the one playing
   longest past its class's preemption time, or one of a quieter sound */
// @retail 0x128a60
short function_128a60(long sound_index, short count, short const *voice_indices)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);
	long best_age = 0;
	short best = NONE;

	for (short i = 0; i < count; i++)
	{
		short voice_index = voice_indices[i];
		s_sound_playback *voice_sound = SOUND_PLAYBACK_GET(g_4e6378[voice_index].sound_index);
		long age = SOUND_SYSTEM->time - voice_sound->start_time;

		if (age >= ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->preemption_time && age > best_age ||
			sound->value_a0 > voice_sound->value_a0)
		{
			best = voice_index;
			best_age = age;
		}
	}
	return best;
}

/* a sound's voices playing the same definition, and those of them from the
   same source (unknown_12a1b0.cpp has the full structures) */
struct s_sound_voice_group
{
	short count;
	short voice_indices[16];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

struct s_looping_voice_counts
{
	s_sound_voice_group definition;
	s_sound_voice_group source;
};

/* counts the other voices playing a sound's definition, and those of them
   from the same source, against its class's limits */
// @retail 0x128500
void function_128500(long sound_index, s_looping_voice_counts *counts)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition = sound_definition_get(sound->definition_index);

	counts->definition.started_this_tick = false;
	counts->definition.count = 0;
	counts->source.count = 0;
	counts->definition.limit = ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->definition_voice_limit;
	counts->source.limit = ((s_sound_promotion_view *)sound_class_definition_get(definition->promotion_index))->source_voice_limit;
	for (short i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		s_sound_voice *voice = &g_4e6378[i];

		if (voice->sound_index != NONE && voice->sound_index != sound_index)
		{
			s_sound_playback *other = SOUND_PLAYBACK_GET(voice->sound_index);

			if (definition->type == voice->definition_type && sound->definition_index == other->definition_index)
			{
				counts->definition.voice_indices[counts->definition.count++] = i;
				if (sound->object_index != NONE && other->object_index != NONE && sound->source == other->source &&
					(sound->object_index == other->object_index ||
					sound->source->same_source && sound->source->same_source(sound->object_index, (s_sound_source_state const *)&sound->marker, other->object_index, (s_sound_source_state const *)&other->marker)))
				{
					counts->source.voice_indices[counts->source.count++] = i;
					if (SOUND_SYSTEM->time == other->start_time)
						counts->definition.started_this_tick = true;
				}
			}
		}
	}
}

/* the flags of a sound class of the sound classes tag */
struct s_sound_class_flags_view
{
	byte unknown00[8];
	word flag0 : 1;
	word shares_object_voice : 1;
	word unknown08 : 14;
};

/* finds a voice for a playing sound: the one it already has; for a class
   whose sounds share their object's voice, a voice of another such sound of
   the same object (reason 13, stopping that sound); otherwise within its
   class's voice limits (reasons 5 and 6 when it must take over one of its
   definition's or its source's voices) */
#pragma inline_depth(0)
PRIVATE __forceinline bool function_128701(short index)
{
	return TEST_FIELD_BIT(((s_sound_class_flags_view *)function_221810(index))->shares_object_voice);
}
#pragma inline_depth()

// @retail 0x128700
short sound_voice_acquire(long sound_index, long *reason)
{
	s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
	s_sound_definition *definition;

	*reason = 0;
	if (sound->value_ac != NONE)
		return sound->value_ac;
	definition = sound_definition_get(sound->definition_index);
	if (function_128701(definition->promotion_index) && sound->object_index != NONE)
	{
		long taken_sound_index = NONE;
		short taken_voice_index = NONE;
		short voice_index = NONE;
		short voice_count = SOUND_SYSTEM->voice_count;

		for (short i = 0; i < voice_count; i++)
		{
			s_sound_voice *voice = &g_4e6378[i];
			long other_index = voice->sound_index;

			if (other_index != NONE)
			{
				s_sound_playback *other = SOUND_PLAYBACK_GET(other_index);

				if (other->object_index == sound->object_index &&
					function_128701(sound_definition_get(other->definition_index)->promotion_index))
				{
					if (definition->type == voice->definition_type)
					{
						sound->location.audible = other->location.audible;
						*reason = 13;
						voice_index = i;
						break;
					}
					taken_voice_index = i;
					taken_sound_index = other_index;
				}
			}
		}
		if (voice_index == NONE)
			voice_index = sound_voice_find(sound_index, reason);
		if (voice_index != NONE && taken_sound_index != NONE)
		{
			function_127320(taken_sound_index, 13);
			sound_voice_free(taken_voice_index);
		}
		return voice_index;
	}
	else
	{
		s_looping_voice_counts counts;

		function_128500(sound_index, &counts);
		if (counts.definition.started_this_tick)
		{
			*reason = 5;
			return NONE;
		}
		if (counts.source.count >= counts.source.limit)
		{
			*reason = 5;
			return function_128a60(sound_index, counts.source.count, counts.source.voice_indices);
		}
		if (counts.definition.count >= counts.definition.limit)
		{
			*reason = 6;
			return function_128a60(sound_index, counts.definition.count, counts.definition.voice_indices);
		}
		return sound_voice_find(sound_index, reason);
	}
}

bool function_12be90(void);

/* advances the sound system's clock and the ambience fades, and fades the
   master gain out while the game asks for it (after its delay) and back in
   once nothing is busy */
// @retail 0x1269f0
void sound_system_update_time(void)
{
	dword now = GetTickCount();
	long elapsed = now - SOUND_SYSTEM->field_14_2;

	SOUND_SYSTEM->field_14_2 = now;
	SOUND_SYSTEM->elapsed_time = (real)elapsed / 1000.0f;
	real seconds = (real)elapsed * 0.001f;
	SOUND_SYSTEM->time += elapsed;
	SOUND_SYSTEM->ambience_fade += seconds;
	SOUND_SYSTEM->previous_ambience_fade += seconds;
	if (g_4e6948 && g_4e6948->flag1120 && g_4e6948->state == 1)
	{
		if (g_4e6948->flag1121)
		{
			if (SOUND_SYSTEM->master_fade_delay == NONE)
				SOUND_SYSTEM->master_fade_delay = (long)(SOUND_SYSTEM->master_fade_times.i * 1000.0f);
			if (SOUND_SYSTEM->master_fade_delay > 0)
			{
				SOUND_SYSTEM->master_fade_delay = SOUND_SYSTEM->master_fade_delay - elapsed > 0 ? SOUND_SYSTEM->master_fade_delay - elapsed : 0;
			}
			if (SOUND_SYSTEM->master_fade_delay == 0)
			{
				real step = SOUND_SYSTEM->elapsed_time / (0.001f > SOUND_SYSTEM->master_fade_times.j ? 0.001f : SOUND_SYSTEM->master_fade_times.j);

				approach_126660(&SOUND_SYSTEM->master_fade, 0.0f - SOUND_SYSTEM->master_fade, step);
			}
		}
		else if (!function_12be90())
		{
			real step = SOUND_SYSTEM->elapsed_time / (0.001f > SOUND_SYSTEM->master_fade_times.k ? 0.001f : SOUND_SYSTEM->master_fade_times.k);

			approach_126660(&SOUND_SYSTEM->master_fade, 1.0f - SOUND_SYSTEM->master_fade, step);
			SOUND_SYSTEM->master_fade_delay = NONE;
		}
	}
	else
	{
		SOUND_SYSTEM->master_fade = 1.0f;
	}
}

struct s_bsp3d;
extern s_bsp3d *g_4e033c;
long function_14a280(s_bsp3d *bsp, long index, point3f *point);
void function_11bed0(s_location *location, point3f const *point);
long function_16bc00(s_record_pool *data, long index);
void sound_voices_update_locations(void);
void looping_sound_update_locations(void);

/* the structure bsp's leaves (8 bytes), as the listeners' locations read them */
struct s_structure_bsp_leaves_view
{
	byte unknown00[0x30];
	struct
	{
		short cluster_index;
		byte unknown02[6];
	} *leaves;
};

/* finds where in the structure bsp the playing sounds and the listeners are */
// @retail 0x125920
void sound_update_locations(void)
{
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	if (sound_system->initialized && sound_system->hardware_available && sound_system->enabled)
	{
		s_record_pool *sounds = g_4e637c;
		long sound_index = data_datum_index(sounds, function_16bc00(sounds, 0));

		while (sound_index != NONE)
		{
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);

			if (sound->location.audible == 1)
			{
				s_location location;

				function_11bed0(&location, &sound->location.spatial.position);
				sound->location.spatial.location = location;
				sound_system = SOUND_SYSTEM;
			}
			sound_index = data_datum_index(sounds, function_16bc00(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
		}
		for (long i = 0; i < 4; i++)
		{
			s_sound_listener *listener = &sound_system->listeners[i];

			if (listener->active)
			{
				listener->leaf_index = function_14a280(g_4e033c, 0, &listener->position);
				listener->cluster_index = listener->leaf_index != NONE ? ((s_structure_bsp_leaves_view *)g_4e0348)->leaves[listener->leaf_index].cluster_index : NONE;
			}
		}
		sound_voices_update_locations();
		looping_sound_update_locations();
	}
}

/* moves an angle toward a target, by at most maximum */
static inline void approach_angle(real *angle, real target, real maximum)
{
	real delta = target - *angle;

	approach_126660(angle, delta, maximum);
}

/* moves the sound system's two environments toward the two requested:
   each request takes the slot already holding it or a faded-out one and
   fades it in over its transition time; slots no request takes fade out */
// @retail 0x126660
void sound_environments_update(s_sound_environment const *requests)
{
	dword used[1];
	long i;

	used[0] = 0;
	for (long request_index = 0; request_index < 2; request_index++)
	{
		s_sound_environment const *request = &requests[request_index];

		if (request->index != NONE)
		{
			long slot = NONE;

			for (i = 0; i < 2; i++)
			{
				if (!(used[i >> 5] & (1 << (i & 31))))
				{
					if (SOUND_SYSTEM->environments[i].index == request->index)
					{
						slot = i;
						break;
					}
					if (0.001f >= SOUND_SYSTEM->environments[i].fade)
						slot = i;
				}
			}
			if (slot != NONE)
			{
				real step = SOUND_SYSTEM->elapsed_time /
					(request->transition_time > 0.001f ? request->transition_time : 0.001f);
				s_sound_environment *environment = &SOUND_SYSTEM->environments[slot];

				if (0.001f >= environment->fade)
				{
					environment->unknown0c = request->unknown0c;
					environment->unknown10 = request->unknown10;
				}
				else
				{
					real maximum = step * k_pi;

					approach_angle(&environment->unknown0c, request->unknown0c, maximum);
					approach_angle(&environment->unknown10, request->unknown10, maximum);
				}
				approach_126660(&environment->unknown18, request->unknown18 - environment->unknown18, step);
				approach_126660(&environment->unknown14, request->unknown14 - environment->unknown14, step);
				approach_126660(&environment->fade, 1.0f - environment->fade, step);
				environment->transition_time = request->transition_time;
				environment->index = request->index;
				used[slot >> 5] |= 1 << (slot & 31);
			}
		}
	}
	s_sound_system_view *sound_system = SOUND_SYSTEM;

	i = 0;
	do
	{
		if (!(used[i >> 5] & (1 << (i & 31))))
		{
			s_sound_environment *environment = &sound_system->environments[i];
			real transition_time = environment->transition_time > 0.001f ? environment->transition_time : 0.001f;
			real step = sound_system->elapsed_time / transition_time;

			approach_126660(&environment->fade, 0.0f - environment->fade, step);
		}
	} while (++i < 2);
}

/* ---- starting a sound ---- */

long __stdcall function_127d00(s_type_99c531 const *source, real maximum_distance, real *distance);
short sound_definition_rate_limit_pitch_range(long stage_index, s_sound_definition const *definition);
struct s_looping_playback_definition;
short function_218f50(s_looping_playback_definition *definition, short previous, real pitch);
short function_219070(short set_index, s_sound_definition const *definition);
struct s_sound_effect_request;
void function_2226b0(long tag_index, s_sound_effect_request *request);
long record_pool_allocate(s_record_pool *data);
long looping_sound_controller_find_and_reference(long definition_index);

/* a sound class of the sound classes tag, as starting a sound reads it */
struct s_sound_class_start_flags
{
	byte unknown00[0xa];
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word unknown0a : 13;
};

/* the flags a playing sound's location starts with, as bytes */
struct s_sound_location_byte_flags
{
	byte flag0 : 1;
	byte unknown00 : 6;
	byte flag7 : 1;
};

/* a flag bit of a word, tested on its zero-extended value */
#define SOUND_FLAG(flags, bit) ((bool)(((dword)(flags) >> (bit)) & 1))

class c_class_219e90
{
public:
	void function_219f60(long count);
};

c_class_219e90 *function_2198f0(long index);

struct s_sound_transmission_view;
bool function_221da0(long listener_index, s_sound_transmission_view const *sound, real scale);

/* the type of a sound's location (1: in the world) */
struct s_sound_location_type_view
{
	byte unknown00[3];
	byte type : 4;
	byte unknown03 : 4;
};

/* the first local player in use, or NONE */
static __forceinline long sound_local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_4e8c20->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* the listener nearest a sound within its maximum distance, and how far it
   is; any local player's for a sound not in the world */
// @retail 0x127d00
long __stdcall function_127d00(s_type_99c531 const *source, real maximum_distance, real *distance)
{
	long listener_index = NONE;
	real result;

	if (((s_sound_location_type_view const *)source)->type != 1)
	{
		listener_index = sound_local_player_first_index();
		result = 0.0f;
	}
	else
	{
		real best = FLT_MAX;

		for (long i = 0; i < 4; i++)
		{
			if (SOUND_SYSTEM->listeners[i].active)
			{
				real listener_distance = sound_source_get_listener_distance(i, (s_sound_location_source const *)source);

				if (best > listener_distance)
				{
					listener_index = i;
					best = listener_distance;
				}
			}
		}
		result = (real)sqrt(best);
		if (function_221da0(listener_index, (s_sound_transmission_view const *)source, result / maximum_distance))
			listener_index = NONE;
		if (!SOUND_FLAG(source->flags, 8) && !SOUND_FLAG(source->flags, 11))
		{
			if (best > maximum_distance * maximum_distance)
			{
				listener_index = NONE;
				result = FLT_MAX;
			}
		}
		else if (listener_index == NONE)
		{
			listener_index = sound_local_player_first_index();
		}
	}
	if (distance)
		*distance = result;
	return listener_index;
}

/* how far sound travels in a millisecond, inverted (0x547f14) */
extern real const g_45e634;
real g_547f14 = g_45e634;

/* whether a sound would be heard: its definition can play, the random skip
   fraction lets it, a listener is in range and it is loud enough; the
   listener goes to *listener_index and why it would not play to *reason */
// @retail 0x126c30
bool function_126c30(s_sound_play_state *state, long tag_index, long *listener_index, long *reason)
{
	s_type_99c531 *location = &state->location;
	bool result = false;
	long failure = 5;

	if (sound_system_available())
	{
		s_sound_definition *definition = sound_definition_get(tag_index);

		if ((definition->format == 1 && definition->type != 2) || (definition->type == 2 && g_47f0e4))
		{
			failure = 1;
			real random = function_x82e52f(&g_4e7408->seed, __FILE__, __LINE__);
			real const *local_cc7843_2 = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].skip_fraction_lower;
			real lower = local_cc7843_2[0];
			real local_cc7843 = lower + (local_cc7843_2[1] - lower) * location->scale;

			if (random > local_cc7843 * function_xaa8231(definition->class_index)->skip_fraction_scale)
			{
				failure = 4;
				if ((byte)function_126bd0(tag_index))
				{
					real distance = sound_get_maximum_distance((s_sound const *)location, tag_index);

					*listener_index = function_127d00(location, distance, &distance);
					if (*listener_index != NONE)
					{
						real distance_gain = sound_get_distance_gain(tag_index, (s_sound const *)location, distance);
						long gain = function_1251e0(definition, location->unknown08, location->scale);
						long distance_decibels = function_2197f0(distance_gain);
						s_decibels inner(*(real *)&distance_decibels + *(real *)&gain);
						s_decibels gain_base(*(real *)&function_xaa8231(definition->class_index)->gain_base);
						s_decibels loudness = gain_base + inner;
						bool forced = SOUND_FLAG(location->flags, 11) || SOUND_FLAG(location->flags, 8);

						if (forced || loudness > s_decibels(-64.0f))
						{
							failure = 0;
							result = true;
						}
					}
				}
			}
		}
	}
	if (reason)
		*reason = failure;
	return result;
}

/* starts a sound from a play state: a new sound with the state's location,
   gain, pitch and source, at a pitch range and permutation; NONE if it would
   be too quiet or none is free */
// MiniMax H (11-19): no new form, no lower score (17): the sound set index is still sign-extended (`movsx ebp, ax`) where retail copies the dword, and 0x219070 is still called with two arguments where retail passes one; both are that callee's declaration in another file.
// MiniMax I (11-19): no new form, no lower score (17): retail copies the whole eax of 0x218f50 and calls 0x219070 with the definition in EDI and one stack argument, while this build keeps the short result and both arguments on the stack; both callees are declared in other files (src/unknown_218ac0.cpp and src/unknown_219070.cpp), which this lane may not edit. BLOCKED-BY 0x218f50 and 0x219070.
// score 17 (was 17): MiniMax I (11-16, round 2): no new form, no lower score: the first difference is still
// 0x219070's call shape, whose declaration lives in another file, and the delayed start still stores the flag byte
// before the start time; MSVC does not hoist stores, so both follow from that callee's declaration. Body unchanged.
// MiniMax I (11-16): no new form, no lower score (17): the first difference is still 0x219070's result - the set
// index is sign-extended here where retail copies the dword, and the call takes two arguments where retail passes
// one; 0x219070's and 0x218f50's declarations live in another file this lane may not edit.
// MiniMax E (11-15): no new form, no lower score (17): the set index is still sign-extended where retail copies the dword, and 0x219070 is still called with two arguments where retail passes one; both live in other files.
// MiniMax H (11-14): no new form, no lower score (17).
// MiniMax H (11-12): no new form, no lower score (17); the first difference is still 0x219070's result, and the one-use short local that lowers it to 15 stays a match-only form.
// MiniMax B (11-11): no new form, no lower score (17); the delayed branch's two stores still swap (retail keeps the
// start time and then the flag byte before the push, ours hoists the flag byte above the add and sinks the start time
// past the push), and the set index is narrowed to a short at the 0x219070 call because 0x218f50 returns short in
// another file; 0x219070's own set index is long here and in its definition.
// MiniMax B (11-11): no new form, no lower score (17); still BLOCKED-BY 0x219070's parameter list and 0x1286b0's variant
// indices, which live in other lanes' files, so the set index's width stays as it is.
// MiniMax C (11-11): the 0x219070 call is a statement of its own now, so the chunk index is pushed after it as
// in retail (15, was 17); left: the range index is still sign extended (`movsx ebp, ax`) where retail copies the
// whole eax (0x218f50 returns short), and the delayed start still sets flag0 before storing the start time.
// MiniMax E (11-11): no new form, no lower score (17); the range index is still sign extended to a short for the
// 0x219070 call and the delayed start still stores the flag byte before the start time; both widths are fixed by
// the callee declarations in other files, so the difference stays here.
// MiniMax G (11-11): no new form, no lower score (17): the range index is sign-extended (movsx ebp, ax) for 0x219070's long set index where retail moves the whole eax, and retail calls 0x219070 with the definition in edi and one stack argument where we push both; that callee's parameter order and its short return are declared in src/unknown_219070.cpp and the variant indices belong to 0x1286b0 in src/unknown_12a1b0.cpp, so this stays BLOCKED-BY 0x219070 and 0x1286b0.
// MiniMax R (11-09): no new form, no lower score; the set index is still narrowed to a short for the
// 0x219070 call and the delayed start still stores the flag byte before the start time.
// MiniMax D (11-08): score 17 (was 17): the set index is sign-extended for the 0x219070 call and that call
// passes its second argument on the stack where retail keeps it in a register (both follow the callee's own
// declaration, which lives in another file), and the delayed start stores the flag byte before the start time.
// MiniMax H (11-07): no new form, no lower score (17); the sound set index is still narrowed to a
// short here (`movsx ebp, ax`) where retail keeps the full value (`mov ebp, eax`), because the
// callee 0x219070 only reads the low half of that parameter, and the tail still stores the flag
// byte and the start time in the other order.
// MiniMax R (11-06): no lower score (17); the movsx at the 0x219070 call comes from 0x218f50 and 0x218f10 returning short (both byte-exact, src/unknown_218ac0.cpp) where retail's caller copies the dword, and declaring them long here scores 80 and leaves the call unresolved.
// MiniMax E (11-05): no new form, no lower score; merging the two set-chunk calls into one site with the
// range and permutation indices in named locals gives 193 (short indices) and 192 (long indices) - our frame
// drops to 8 against retail's 0xc. Reverted.
// MiniMax E (11-10): no new form, no lower score (17); the note below already lists the named short and the
// flags pointer, and both stay as they are.
// score 15 (was 17): left: the range index is sign-extended (`movsx ebp, ax`, one byte) for
// 0x219070's long set index and the delayed start sets flag0 before storing the start time.
// Earlier: the 0x219070 call ran after the chunk index push, and the
// two set-chunk calls narrow their indices to char
// 0x219070's long set index, the 0x219070 call runs after the chunk index push, and the
// delayed start sets flag0 before storing the start time. Earlier: the two set-chunk calls narrow their indices to char
// (byte loads, a sign-extended range index) where retail passes words, and
// the delayed start sets flag0 before storing the start time. BLOCKED-BY
// 0x1286b0 (its two index parameters are short in retail: 0x128ca0 widens
// char fields to 16 bits for them) and 0x219070 (short set index). With both,
// a flags pointer for flag0 and the 0x219070 result in a named short, it
// matches. Tried here: that named short alone 21; the flags pointer alone 19. Round 30 (plain):
// flag0 set through the s_sound_playback_flags cast with no pointer local 23 (only a separate
// pointer keeps the bit store after the start-time store; screened: `flags |= 1`, the store
// order, `delay + time`, `+=` all hoist it); the pitch range local short 59; the named short
// with the flags pointer 17 (left: the byte variant loads and the 0x219070 movsx); one time
// local for both start-time stores 83 (825 bytes, the tails merge).
// Round 121: 0x1286b0's two index parameters made short (retail's callers 0x128ca0 and
// 0x21c400 sign-extend char fields to 16 bits for them), every call updated: 23 -> 17 (kept).
// Then (plain-equivalent `--fast` with the set-chunk callers): the 0x219070 result in a named
// short 15 (BLOCKED-BY 0x219070: only its movsx and the flag0 order are left); that with a short
// range-index local 53; a short range-index local alone 53; the flags pointer (diagnostic) 13;
// a short chunk index 17; literal zero chunk index and fade times 17, as one chained store 19.
// Round 73 (plain): flag0 set before the start-time store 18; `delay + SOUND_SYSTEM->time` 17;
// `sound->flags |= 1` for flag0 17, before the start-time store 18; `delay + time` with flag0 first 18.
// P346: Existing word/byte delayed-start writers with selected-permutation and delay results:
// reduced 198/204/198/204/198/204/198/204 against control 197 (868 bytes; full 17/865).
// NOT kept: reduced scores and byte-writer length regress; all one-use results, include and body restored.
// MiniMax C (11-11), NOT kept (coordinator 11-11): 17 -> 15 only from 0x219070's result in a one-use short local passed to sound_playback_set_chunk (match-only form); body at 17.
// MiniMax B (11-14): no new form, no lower score (17); the sound set index is still sign extended
// (`movsx ebp, ax`) where retail copies the dword, because 0x218f50 and 0x218f10 return short in
// src/unknown_218ac0.cpp; declaring them long here leaves both calls unresolved (the linker puts the
// return type in the name: LNK2001 on `long __fastcall function_218f50(...)`), and the delayed start
// still stores the flag byte before the start time.
// MiniMax E (11-16): no new form, no lower score (17); the set index is still sign-extended where retail copies the
// dword and 0x219070 is still called with two arguments where retail passes one; both are that callee's declaration in
// another file (BLOCKED-BY 0x219070 and 0x218f50), and the chunk index is still pushed before that call.
// MiniMax R (11-15): no new form, no lower score (17): the sound set index is still sign-extended where
// retail copies the dword and 0x219070 is still called with two arguments where retail passes one; both are
// fixed by that callee's declaration in another file, so this one stays BLOCKED-BY 0x219070 and 0x218f50.
// MiniMax B (11-18): no lower score kept (17): a byte-level comparison of the reduced image shows our function
// is one byte longer than retail's, and all of it is the sign extension of the set index (`movsx ebp, ax`, three
// bytes) where retail copies the dword (`mov ebp, eax`, two bytes). Retail's copy needs the callee's return type
// to be an unsigned short, and the caller's declaration has to match the callee's mangled name exactly: declaring
// 0x218f50 as int or as unsigned short in this file breaks the binding (the call turns into a stack-passed float
// call to an unresolved address, and the score goes to 80 and 81), so that return type lives in
// src/unknown_218ac0.cpp, outside this lane. The second difference, the chunk index pushed before the 0x219070
// call where retail pushes it after, is fixed by evaluating the permutation in its own statement (score 15), but
// that needs a one-use local; the third, the flag byte stored before the start time where retail stores it after,
// is a statement order. BLOCKED-BY 0x218f50.
// MiniMax A (11-18): no new form kept, no lower score (17): the sound set index is still sign-extended
// (`movsx ebp, ax`) where retail copies the dword (`mov ebp, eax`), and 0x219070 is still called with two
// arguments where retail passes one and returns a word shorter. Calling 0x218f50 through a __fastcall function
// pointer measures 91 and calling 0x219070 through a __stdcall one measures 31, both worse than 17, so both were
// reverted and the body stands. Both declarations live in other files, so neither can be changed from here:
// BLOCKED-BY 0x218f50 and 0x219070.
// score 17 (was 17): unchanged this round: the sound set index is sign-extended where retail copies the dword
// (one byte longer) and 0x219070 is called with two arguments where retail passes one; both live in other files.
// MiniMax G (11-18): no new form, no lower score (17): the sound set index is still sign-extended (movsx ebp, ax) where
// retail copies the dword, because 0x218f50 is declared to return a short in another file, and 0x219070 is still called
// with two arguments where retail passes one. BLOCKED-BY 0x218f50 and 0x219070.
// score 17 (was 17): unchanged this round: our code is one byte longer - the sound set index is sign-extended
// (`movsx ebp, ax`) where retail copies the dword, and we call 0x219070 with two arguments where retail passes one.
// MiniMax S (11-14): no lower score (17): the set index is still sign-extended (movsx ebp, ax) where retail copies
// the dword, and this build still pushes two arguments where retail calls 0x219070 with one; both are fixed by that
// callee's declaration in another file, and the delayed start still stores the flag byte before the start time.
// MiniMax A (11-17): no new form kept, no lower score (17): the range value as a short local scores 53 in the reduced image and 52 in the full image (the sign extension moves to the 0x219070 call as movsx eax, bp where retail copies the dword), and the long local is the only form that reaches retail's mov ebp, eax; the delayed start still stores the start time at offset 0x8c before the flag byte at +4 where this build sets the flag byte first. BLOCKED-BY 0x218f50 and 0x219070.
// Matched in a full build with stand-in SDK headers (was 17): see the pull request; the change includes the
// declaration of function_219070 used here and by its other caller.
// @retail 0x126000
long function_126000(long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage)
{
	s_sound_definition *definition = sound_definition_get(tag_index);
	real const *base_gain = (state->flags & 0x80) ? &state->gain : (real const *)&g_440c48;
	long gain = sound_definition_random_gain(definition);
	*(real *)&gain = *base_gain + *(real *)&gain;
	long definition_gain = function_1251e0(definition, state->location.unknown08, state->location.scale);
	long decibels = decibels_add(gain, definition_gain);
	long result = NONE;

	if (*(real *)&decibels > -64.0f)
	{
		function_2226b0(tag_index, (s_sound_effect_request *)state);
		result = record_pool_allocate(g_4e637c);
		if (result != NONE)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(result);
			long delay = (long)(sqrt(sound_source_get_listener_distance(listener_index, (s_sound_location_source const *)&state->location)) * g_547f14);
			long chunk_index;

			sound->state = 0;
			sound->value_ac = NONE;
			sound->priority = state->priority;
			sound->listener_index = (char)listener_index;
#pragma inline_depth(0)
			sound->pitch = sound_definition_random_pitch(definition, &g_4e7408->seed);
#pragma inline_depth()
			*(long *)&sound->gain = gain;
			sound->seed = g_4e7408->seed;
			sound->flags = (state->flags & 0x2) ? state->playback_flags : 0;
			sound->object_index = (state->flags & 0x8) ? state->object_index : NONE;
			sound->location = state->location;
			if (definition->flags & 0x8)
				((s_sound_location_byte_flags *)&sound->location)->flag0 = true;
			if (TEST_FIELD_BIT(((s_sound_class_start_flags *)function_221810(definition->promotion_index))->flag2))
				((s_sound_location_byte_flags *)&sound->location)->flag7 = true;
			sound->value_a2 = (char)((state->flags & 0x40) ? state->value8e : NONE);
			sound->value_a4 = (state->flags & 0x200) ? state->value90 : NONE;
			sound->platform_playback = (state->flags & 0x100) ? state->platform_playback : NONE;
			if (state->flags & 0x10)
			{
				sound->effect_index = looping_sound_controller_find_and_reference(state->effect_index);
				if (sound->effect_index != NONE)
					function_2198f0(sound->effect_index)->function_219f60(1);
			}
			else
			{
				sound->effect_index = NONE;
			}
			sound->unknown03 = NONE;
			if (state->flags & 0x20)
			{
				sound->source = state->source;
				memcpy(sound->source_data, state->source_data, (word)state->source_data_size > sizeof(sound->source_data) ? sizeof(sound->source_data) : state->source_data_size);
			}
			else
			{
				sound->source = NULL;
			}
			chunk_index = 0;
			if (state->flags & 0x400)
			{
				sound_playback_set_chunk(result, tag_index, state->variant0, state->variant1, (short)chunk_index);
			}
			else
			{
				short arg_58ecd0;

				if (rate_limit_stage != NONE)
				{
					arg_58ecd0 = sound_definition_rate_limit_pitch_range(rate_limit_stage, definition);
				}
				else
				{
					short const *pitch_bounds = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[definition->playback_index].pitch_lower;
					real lower = (real)pitch_bounds[0];

					arg_58ecd0 = function_218f50((s_looping_playback_definition *)definition, NONE, ((real)pitch_bounds[1] - lower) * state->location.scale + sound->pitch + lower);
				}
				short permutation = function_219070(arg_58ecd0, definition);
				sound_playback_set_chunk(result, tag_index, (short)arg_58ecd0, permutation, (short)chunk_index);
			}
			sound->value_a0 = (char)rate_limit_stage;
			sound->fade_end_time = chunk_index;
			sound->fade_start_time = chunk_index;
			if (delay > 100 && !SOUND_FLAG(sound->location.flags, 8) && !SOUND_FLAG(sound->location.flags, 11))
			{
				s_sound_playback_flags *flags = (s_sound_playback_flags *)&sound->flags;
				sound->start_time = SOUND_SYSTEM->time + delay;
				flags->flag0 = true;
			}
			else
			{
				sound->start_time = SOUND_SYSTEM->time;
			}
			function_125e60((s_looping_track_sound *)sound);
		}
	}
	return result;
}

/* starts a looping sound's track: as a sound is started from a play state,
   with why it did not start in *reason */
struct s_looping_detail_request;

// @retail 0x125f70
long function_125f70(long definition_index, s_looping_detail_request *request, long *reason)
{
	long result = NONE;
	long listener_index;

	if (sound_system_available() && function_126c30((s_sound_play_state *)request, definition_index, &listener_index, reason))
	{
		long rate_limit_stage;

		if (sound_definition_rate_limited(definition_index, &rate_limit_stage))
		{
			result = NONE;
			if (reason)
				*reason = 2;
		}
		else
		{
			result = function_126000(definition_index, listener_index, (s_sound_play_state *)request, rate_limit_stage);
			if (reason && result == NONE)
				*reason = 3;
		}
	}
	return result;
}

void function_191270(void);

/* the bytes of a sound address the driver's buffers take (unknown_124f90) */
long g_47f0e0;

/* the sound globals tag the globals name (0x20) */
struct s_globals_sound_globals_view
{
	byte unknown00[0x20];
	long sound_globals_index;
};

/* resets the sound system for a new map: the sound globals tag, the master
   fade, the clock, the ambiences, the environments and the listeners */
// @retail 0x125690
void function_125690(void)
{
	s_tag_header_globals *globals = g_4e034c;
	s_globals_sound_globals_view *header = (s_globals_sound_globals_view *)(globals->header ? globals->header_alt : NULL);
	long i;

	g_51ebd4 = (s_sound_globals *)g_4e3b44[header->sound_globals_index & 0xffff].bytes;
	SOUND_SYSTEM->master_fade = 1.0f;
	SOUND_SYSTEM->enabled = true;
	SOUND_SYSTEM->field_14_2 = GetTickCount();
	SOUND_SYSTEM->time = 0;
	SOUND_SYSTEM->ambience_index = NONE;
	SOUND_SYSTEM->previous_ambience_index = NONE;
	s_sound_environment *environments = SOUND_SYSTEM->environments;
	environments[0].fade = 0.0f;
	environments[0].index = NONE;
	environments[0].unknown0c = 0.0f;
	environments[0].unknown10 = 2.0f * k_pi;
	environments[1].fade = 0.0f;
	environments[1].index = NONE;
	environments[1].unknown0c = 0.0f;
	environments[1].unknown10 = 0.0f;
	for (i = 0; i < 4; i++)
		SOUND_SYSTEM->listeners[i].active = false;
	sound_mix_apply();
	function_191270();
	SOUND_DRIVER_GLOBALS->impulse_ids[0] = NONE;
	SOUND_DRIVER_GLOBALS->impulse_ids[1] = NONE;
	g_47f0e0 = g_4e6948->state == 3 ? 0x10000 : 0x4000;
}

/* normalizes a vector, returning its length (left alone when it is near zero) */
static inline real sound_vector_normalize(vector3f *v)
{
	real length = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);

	real i = v->i;
	real j = v->j;
	real k = v->k;

	if (!(0.0001f > fabs(length)))
	{
		real inverse = 1.0f / length;

		v->i = inverse * i;
		v->j = j * inverse;
		v->k = k * inverse;
	}
	return length;
}

/* the doppler shift of a sound for a listener, in cents: from the speeds of
   the listener and the sound toward each other, the speed of sound 111.5
   world units a second, the frequency ratio between 1/8 and 4 */
// @retail 0x12a9d0
real function_12a9d0(long listener_index, s_sound_position const *position)
{
	s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
	vector3f direction;
	vector3f velocity;
	vector3f listener_velocity;
	real listener_speed;
	real source_speed;
	real ratio;

	vector3d_from_points3d(&listener->position, &position->position, &direction);
	sound_vector_normalize(&direction);
	/* the listener's scale, axes and position form a transform4x3f, as at the 0x142700 call below */
	transform4x3f const *matrix = (transform4x3f const *)&listener->velocity_scale;
	velocity.i = listener->velocity.i;
	velocity.j = listener->velocity.j;
	velocity.k = listener->velocity.k;
	if (matrix->scale != 1.0f)
	{
		velocity.i = matrix->scale * velocity.i;
		velocity.j = matrix->scale * velocity.j;
		velocity.k = matrix->scale * velocity.k;
	}
	function_2477b1(&matrix->rotation, &velocity, &listener_velocity);
	listener_speed = 0.0f - dot3f(&listener_velocity, &direction);
	source_speed = dot3f(&position->velocity, &direction) + 111.548553f;
	ratio = (111.548553f - listener_speed) / (source_speed > 0.001f ? source_speed : 0.001f);
	return (real)log(PIN(ratio, 0.125, 4.0f)) * 1731.234f;
}

void looping_sound_controllers_synchronize(bool initial_playback);
void function_21f570(void);
void function_21f5a0(void);
void function_21d4d0(void);

/* pauses or resumes the voices and impulse buffers together */
#pragma inline_depth(0)
// @retail 0x125a90
void function_125a90(long value)
{
	bool paused = value == 0;

	if (paused != SOUND_SYSTEM->unknown7b)
	{
		SOUND_SYSTEM->changing_pause = true;
		SOUND_SYSTEM->unknown7b = paused;
		switch (value)
		{
		case 0:
			for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
				sound_voice_reset_stream((short)i);
			function_21f570();
			break;
		case 1:
			for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
				sound_voice_restart_stream((short)i);
			looping_sound_controllers_synchronize(true);
			function_21f5a0();
			SOUND_SYSTEM->field_14_2 = GetTickCount();
			break;
		}
		SOUND_SYSTEM->changing_pause = false;
	}
}
#pragma inline_depth(255)

/* clears the effects and stops sounds in the initial playback state */
// @retail 0x126400
void function_126400(void)
{
	if (SOUND_SYSTEM->initialized)
	{
		function_21d4d0();
		s_record_pool *sounds = g_4e637c;
		long sound_index = data_datum_index(sounds, function_16bc00(sounds, 0));

		while (sound_index != NONE)
		{
			s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);

			if (!sound->state)
			{
				function_127320(sound_index, 10);
				sounds = g_4e637c;
			}
			sound_index = data_datum_index(sounds, function_16bc00(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
		}
	}
}

struct s_voice_playing_sound;
long sound_voice_find_or_create(s_voice_playing_sound const *sound);

struct s_driver_voice_index_view
{
	word identifier;
	short buffer_index;
	byte unknown04[0x6c - 4];
};

static __forceinline short sound_voice_find_available_channel(long type);

static inline short sound_voice_find_available_channel(long type)
{
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_4e6380;
	short result = NONE;

	for (long i = system->first_channel[type]; i <= system->last_channel[type]; i++)
	{
		if (bit_vector_test(system->free_bits, i) && !bit_vector_test(system->streaming_bits, i))
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

static __forceinline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound);

/* finds a free channel and a buffer for a voice and assigns them to it; false
   when there is no channel, or no buffer where one is needed. Retail tests the low
   byte of the complemented buffer status for the playing bit, and sign-extends the
   voice's type byte straight from memory (the search takes a long). */
static inline bool sound_voice_assign_channel(s_sound_voice *voice, s_sound_playback *sound)
{
	short channel = sound_voice_find_available_channel((char)voice->definition_type);

	if (channel == NONE)
		return false;
	short buffer_index = NONE;
	long driver_index = NONE;
	char requested_buffer = (char)sound->value_a2;

	if (requested_buffer != NONE)
	{
		DWORD status;
		IDirectSoundBuffer_GetStatus(SOUND_DRIVER_GLOBALS->voices[requested_buffer].buffer, &status);
		if ((byte)~status & DSBSTATUS_PLAYING)
			buffer_index = (char)sound->value_a2;
	}
	else if (sound->priority & 2)
	{
		driver_index = sound_voice_find_or_create((s_voice_playing_sound const *)sound);
		if (driver_index != NONE)
			buffer_index = ((s_driver_voice_index_view *)g_502114->data)[driver_index & 0xffff].buffer_index;
	}
	if (buffer_index == NONE && ((sound->priority & 2) || (char)sound->value_a2 != NONE))
		return false;
	s_sound_system_channels_view *system = (s_sound_system_channels_view *)g_4e6380;
	voice->unknown0e = buffer_index;
	voice->channel_index = channel;
	voice->driver_voice_index = driver_index;
	bit_vector_set(system->streaming_bits, channel, true);
	bit_vector_set(system->free_bits, voice->channel_index, false);
	return true;
}

/* assigns a free channel and, when needed, a shared driver voice.
   Retail's three results are separate values: true at the entry (returned by the
   paths that need no channel), the step's false kept across the two failure calls,
   and the step's true after the stores; so the search, the buffer choice and the
   stores are one inlined step whose result is assigned here. */
// @retail 0x1295e0
bool __stdcall function_1295e0(short voice_index)
{
	bool result = true;
	s_sound_voice *voice = &g_4e6378[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);

	if (voice->channel_index == NONE || ((sound->priority & 2) && voice->unknown0e == NONE))
	{
		result = sound_voice_assign_channel(voice, sound);
		if (!result)
		{
			function_127320(voice->sound_index, 7);
			sound_voice_free(voice_index);
		}
	}
	return result;
}

struct s_sound_driver_voice_parameters
{
	byte flags;
	byte unknown01[3];
	point3f position;
	real obstruction;
	real occlusion;
	real decibels;
	real occlusion_rate;
	real obstruction_rate;
};

bool sound_voice_update(s_voice_playing_sound const *sound, bool *orphaned, long voice_index);
point3f *function_142700(transform4x3f const *matrix, point3f const *point, point3f *out);
void sound_driver_voice_update(long voice_index, s_sound_driver_voice_parameters const *parameters);

static __forceinline void function_129791(s_sound_driver_voice *arg_0)
{
	arg_0->flags &= ~2;
}

// @retail 0x129790
void function_129790(short voice_index, vector3f const *attenuation)
{
	s_sound_voice *voice = &g_4e6378[voice_index];
	s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
	voice->unknown0b = voice->unknown0a;
	voice->unknown0a = 0;
	switch (sound->location.audible)
	{
	case 1:
	case 2:
		if (sound->priority & 2)
		{
			bool orphaned = true;
			if (voice->unknown0e != NONE && (voice->driver_voice_index == NONE ||
				sound_voice_update((s_voice_playing_sound const *)sound, &orphaned, voice->driver_voice_index)))
			{
				long listener_index = sound->listener_index;
				s_sound_listener *listener = &SOUND_SYSTEM->listeners[listener_index];
				point3f position;
				if (sound->location.audible == 1)
				{
					sound_source_get_position((s_sound_location_source const *)&sound->location, listener_index, &position);
					function_142700((transform4x3f const *)&listener->velocity_scale, &position, &position);
				}
				else
					position = sound->location.spatial.position;
				if (orphaned)
					function_129791(SOUND_DRIVER_GLOBALS->voices + voice->unknown0e);
				s_sound_definition *definition = sound_definition_get(sound->definition_index);
				s_sound_driver_voice_parameters parameters;
				parameters.position = position;
				if (attenuation)
				{
					short index = definition->promotion_index;
					real scale = *(real *)((byte *)function_221810(index) + 0x50);
					real gain = 1.0f - attenuation->j * scale;
					parameters.occlusion = PIN(attenuation->i * scale, 0.0f, 1.0f);
					parameters.obstruction = PIN(attenuation->k * scale, 0.0f, 1.0f);
					long decibels = function_2197f0(gain);
					long base = *(long *)((byte *)function_221810(index) + 0x10);
					parameters.decibels = *(real *)&base + *(real *)&decibels;
					parameters.obstruction_rate = *(real *)((byte *)function_221810(index) + 0x54) * SOUND_SYSTEM->elapsed_time;
					parameters.occlusion_rate = *(real *)((byte *)function_221810(index) + 0x58) * SOUND_SYSTEM->elapsed_time;
				}
				else
				{
					parameters.occlusion = 0.0f;
					parameters.obstruction = 0.0f;
					*(long *)&parameters.decibels = *(long *)((byte *)function_221810(definition->promotion_index) + 0x10);
					parameters.obstruction_rate = 0.0f;
					parameters.occlusion_rate = 0.0f;
				}
				dword flags;
				if (listener->unknown07 != 0) flags = 1;
				else flags = 0;
				*(dword *)&parameters.flags = flags | 2;
				sound_driver_voice_update(voice->unknown0e, &parameters);
			}
		}
		break;
	case 0:
		if ((bool)(((dword)sound->location.flags >> 12) & 1))
		{
			if (attenuation)
			{
				real scale = *(real *)((byte *)function_221810(sound_definition_get(sound->definition_index)->promotion_index) + 0x50);
				sound->location.scale *= 1.0f - PIN(attenuation->k * scale, 0.0f, 1.0f);
			}
			else if (*(short *)((byte *)sound + 0x46) != g_4686c4)
				sound->location.scale = 0.0f;
		}
		break;
	}
}

// @retail 0x129380
void function_129380(vector3f const *const *voice_values, vector3f const *const *channel_values)
{
	for (long local_index = 0; local_index < SOUND_SYSTEM->voice_count; local_index++)
	{
		s_sound_voice *voice = &g_4e6378[(short)local_index];
		if (voice->sound_index != NONE && !voice->stream_reset)
		{
			if (voice->unknown0e != NONE)
				function_129790((short)local_index, voice_values[voice->unknown0e]);
			else if (voice->channel_index != NONE)
				function_129790((short)local_index, channel_values[voice->channel_index]);
		}
	}
}

// @retail 0x128020
void function_128020(void)
{
	s_record_pool *sounds = g_4e637c;
	long sound_index = data_datum_index(sounds, function_16bc00(sounds, 0));
	while (sound_index != NONE)
	{
		sounds = g_4e637c;
		s_sound_playback *sound = (s_sound_playback *)sounds->data + (sound_index & 0xffff);
		s_sound_definition *definition = sound_definition_get(sound->definition_index);
		s_sound_rate_limit *limit = sound_rate_limit_get(definition->rate_limit_index);
		short voice_index = sound->value_ac;
		if (voice_index != NONE && g_4e6378[voice_index].stream_reset)
			goto skip_to_next;
		if ((bool)(((dword)sound->flags >> 9) & 1) && TEST_FIELD_BIT(sound->flag6) &&
			!(*(byte *)((byte *)g_51ebe4 + g_4e6378[voice_index].channel_index * 0x34 + 0xd) & 7))
		{
			function_127320(sound_index, 2);
			goto skip_to_next;
		}
		if (limit && sound->value_a0 != NONE && sound->value_a0 < limit->field_0 &&
			sound->start_time == limit->field_14_2 && sound->start_time < limit->end_time)
		{
			function_127320(sound_index, 0xf);
			goto skip_to_next;
		}
/* retail calls these two out of line */
#pragma inline_depth(0)
		if (!sound_playback_update_location(sound_index))
#pragma inline_depth()
		{
			function_127320(sound_index, 3);
			goto skip_to_next;
		}
		if (definition->flags & 8)
			((s_sound_location_byte_flags *)&sound->location)->flag0 = true;
		{
			real maximum;
			s_type_99c531 *location = &sound->location;
			word location_flags = *(word *)location;
			if ((bool)((location_flags >> 3) & 1))
				maximum = *(real *)((byte *)location + 0x38);
			else
			{
				s_sound_definition *current = sound_definition_get(sound->definition_index);
				if (current->flags & 0x800)
				{
#pragma inline_depth(0)
					maximum = *(real *)((byte *)function_221810(current->promotion_index) + 0x1c);
#pragma inline_depth(255)
				}
				else
					maximum = function_xaa8231(current->class_index)->maximum_distance;
			}
			long listener = function_127d00(location, maximum, NULL);
			if (listener == NONE)
			{
				if (!TEST_FIELD_BIT(sound->flag2))
				{
					if (sound_index != NONE)
					{
						s_sound_playback *fading = SOUND_PLAYBACK_GET(sound_index);
						fading->fade_gain = function_12a810(sound_index);
						fading->fade_curve = 0;
						fading->fade_start_time = 2000;
						fading->fade_end_time = NONE;
						flags_set_bit(&fading->flags, 7, true);
					}
					sound->flag2 = true;
				}
			}
			else
			{
				sound->listener_index = (char)listener;
				if (TEST_FIELD_BIT(sound->flag2))
				{
#pragma inline_depth(0)
					function_126df0(0, sound_index, NONE, 0.5f);
#pragma inline_depth()
					sound->flag2 = false;
				}
			}
		}
	skip_to_next:
		sounds = g_4e637c;
		sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1));
	}
}

struct s_voice_position_entry
{
	long listener;
	byte unknown04[0x20];
	point3f position;
	vector3f result;
	long index;
	long object;
	bool flag44;
	bool flag45;
	bool flag46;
	bool flag47;
};

struct s_voice_position_batch
{
	long count;
	s_voice_position_entry entries[0x48];
};

/* the class flag 0x129100 reads (bit 6 of byte +0xa of a sound class) */
struct s_sound_class_flags_129100
{
	byte unknown00[0xa];
	word unknown0a : 6;
	word flag6 : 1;
	word unknown0a7 : 9;
};

/* the first flags of a playing sound's location, as a word */
struct s_sound_location_flags_129100
{
	word flag0 : 1;
	word unknown01 : 6;
	word flag7 : 1;
	word unknown08 : 8;
};

/* marks a voice buffer as seen */
static inline void seen_set_129100(dword *seen, long index)
{
	seen[index >> 5] |= 1 << (index & 31);
}

// @retail 0x129100
void function_129100(s_voice_position_batch *batch, vector3f **buffers, vector3f **channels)
{
	dword seen[3];

	memset(seen, 0, sizeof(seen));
	for (long i = 0; i < SOUND_SYSTEM->voice_count; i++)
	{
		if (batch->count == 0x48)
			break;
		s_sound_voice *voice = &g_4e6378[(short)i];
		if (voice->sound_index == NONE || voice->stream_reset || !function_1295e0((short)i))
			continue;
		s_sound_playback *sound = SOUND_PLAYBACK_GET(voice->sound_index);
		s_sound_location_source *source = (s_sound_location_source *)&sound->location;
		byte *location = (byte *)&sound->location;
		s_sound_location_flags_129100 *location_flags = (s_sound_location_flags_129100 *)&sound->location;
		bool spatial = source->spatialization == 1 && !TEST_FIELD_BIT(sound->flag2) &&
			!TEST_FIELD_BIT(location_flags->flag7) && !TEST_FIELD_BIT(sound->location.flag0);
		bool local = source->spatialization == 0 && !TEST_FIELD_BIT(sound->flag2) &&
			(bool)(((dword)*(word *)location >> 12) & 1) && *(short *)((byte *)sound + 0x46) == g_4686c4;
		if (spatial)
		{
			short buffer = voice->unknown0e;
			if (buffer == NONE || (seen[buffer >> 5] & (1 << (buffer & 31))))
				continue;
			seen_set_129100(seen, buffer);
			batch->count++;
			s_sound_definition *definition = sound_definition_get(sound->definition_index);
			s_voice_position_entry *entry = &batch->entries[batch->count - 1];
			entry->listener = sound->listener_index;
			entry->position = *(point3f *)((byte *)sound + 0x24);
			entry->index = *(short *)((byte *)sound + 0x44);
			entry->object = *(long *)((byte *)sound + 0x40);
			entry->flag44 = false;
			entry->flag46 = TEST_FIELD_BIT(location_flags->flag7);
			entry->flag45 = false;
			entry->flag47 = TEST_FIELD_BIT(((s_sound_class_flags_129100 *)function_221810(definition->promotion_index))->flag6) || (definition->flags & 0x20);
			entry->result.i = 0.0f;
			entry->result.k = 0.0f;
			entry->result.j = 0.0f;
			buffers[voice->unknown0e] = &entry->result;
		}
		else if (local && voice->channel_index != NONE)
		{
			s_voice_position_entry *entry = &batch->entries[++batch->count - 1];
			entry->listener = sound->listener_index;
			entry->position = *g_468788;
			entry->index = *(short *)((byte *)sound + 0x44);
			entry->object = NONE;
			entry->flag44 = true;
			entry->flag46 = true;
			entry->flag45 = false;
			entry->flag47 = true;
			entry->result.i = 0.0f;
			entry->result.k = 0.0f;
			entry->result.j = 0.0f;
			channels[voice->channel_index] = &entry->result;
		}
	}
}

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

long function_2193d0(s_animation_state *state, s_animation_ref *ref);

// @retail 0x1282d0
void function_1282d0(void)
{
	s_record_pool *sounds = g_4e637c;
	long sound_index = data_datum_index(sounds, function_16bc00(sounds, 0));
	for (; sound_index != NONE;
	     sounds = g_4e637c, sound_index = data_datum_index(sounds, data_find_index(sounds, sound_index == NONE ? 0 : (sound_index & 0xffff) + 1)))
	{
		s_sound_playback *pending = NULL;
		if (SOUND_PLAYBACK_GET(sound_index)->start_time <= SOUND_SYSTEM->time)
		{
			s_sound_playback *sound = SOUND_PLAYBACK_GET(sound_index);
			if ((byte)function_125e60((s_looping_track_sound *)sound))
			{
				long reason;
				short voice_index = sound_voice_acquire(sound_index, &reason);
				if (voice_index != NONE)
				{
					s_sound_voice *voice = &g_4e6378[voice_index];
					if (voice->sound_index != sound_index)
					{
						if (voice->sound_index != NONE)
						{
							function_127320(voice->sound_index, reason);
							sound_voice_free(voice_index);
						}
						voice->sound_index = sound_index;
						sound->start_time = SOUND_SYSTEM->time;
						sound->value_ac = voice_index;
					}
					if (!TEST_FIELD_BIT(sound->source_updated) && sound->source && sound->source->proc1)
						sound->source->proc1(sound->object_index, sound->definition_index, sound_index, (long)&sound->marker);
				}
				else
					function_127320(sound_index, 7);
			}
			else if (sound->value_ac == NONE)
				pending = sound;
		}
		if (pending)
		{
			s_sound_definition *definition = sound_definition_get(pending->definition_index);
			short mode = TEST_FIELD_BIT(pending->flag4) ? 1 : *(short *)((byte *)function_221810(definition->promotion_index) + 0xe);
			switch (mode)
			{
			case 0:
				{
					s_sound_pitch_range *range = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[definition->pitch_range_base + pending->pitch_range_index];
					if (!(bool)((*(word *)((byte *)function_221810(definition->promotion_index) + 0xa) >> 5) & 1) &&
						(short)function_2193d0((s_animation_state *)range, (s_animation_ref *)definition) == NONE)
						((s_animation_state *)range)->function_219310((s_animation_ref *)definition, pending->permutation_index);
					function_127320(sound_index, 0xe);
				}
				break;
			case 1:
				continue;
			default:
				__assume(0);
			}
		}
	}
}

struct s_looping_channel_spatialization;

struct s_type_12a1b0_four_values
{
	real field_0[4];
};

struct s_type_12a1b0_spatial
{
	dword field_0;
	long field_4;
	long field_8;
	long field_c;
	long field_10;
	real field_14;
	real field_18;
	vector3f field_1c;
	s_type_12a1b0_four_values field_28;
};

vector3f *vector3d_decompress(dword arg_0, vector3f *arg_1);

vector3f *function_1427f0(transform4x3f const *arg_0, vector3f const *arg_1, vector3f *arg_2);

// score MATCH (was 101): MiniMax I (11-16, round 2): no new form, no lower score: the 0x221810 lookup that retail calls
// out of line is still expanded through the inlined caller, and keeping the call out of line needs the inline-depth
// pair the rules drop (the notes below measure 4 with it); the call boundaries otherwise agree with retail's. Body
// unchanged.
// MiniMax E (11-15): no new form, no lower score (101): the call boundaries agree with retail's except that 0x221810 is expanded here where retail calls it out of line, and its definition is in src/unknown_221490.cpp. BLOCKED-BY 0x221810.
// MiniMax C (11-15): no new form, no lower score (101): the body stands as found.
// MiniMax H (11-12): no new form, no lower score (101); retail still expands 0x16f3a0 where ours keeps the call, which is a caller-side decision in a file I may not edit.
// MiniMax H (11-11): no new form, no lower score (101); the body is unchanged, because the lookup of the
// object type is still expanded where retail calls it out of line and the depth pair that would keep it
// out of line is ruled out; 0x221810 lives in src/unknown_221490.cpp, which this lane may not edit.
// MiniMax C (11-11): no new form, no lower score (101); the class lookup is still expanded by the compiler where retail calls 0x221810 out of line, and the depth pair that would keep it out of line is ruled out.
// MiniMax E (11-11): no new form, no lower score (101); the lookup of the object type is still expanded by the
// compiler where retail calls it out of line, and that expansion shifts the rest of the listing; the depth pair
// that would keep it out of line is ruled out, so the difference stays here.
// MiniMax C (11-14): no new form, no lower score (101): the class lookup 0x221810 is still expanded where retail
// calls it out of line, and that expansion accounts for about 97 of the 101; the two smaller differences (the flag
// byte's or against a store, and the fade gain sum's load order) stay, and keeping the call out of line needs a
// declaration in another lane's file, which the rules exclude.
// MiniMax D (11-15): no new form, no lower score (101): the type lookup 0x221810 is still expanded here where retail
// calls it out of line, which shifts the rest of the listing, and that lookup's body is in another file.
// score 101 (was 101): unchanged this round: the class lookup 0x221810 is still expanded where retail calls it
// out of line, which shifts the rest of the listing; 0x221810 lives in src/unknown_221490.cpp, which this lane
// may not edit, and the depth pair that would keep it out of line is ruled out.
// MiniMax E (11-16): no new form, no lower score (101); the class lookup 0x221810 is still expanded where retail calls
// it out of line, which shifts the rest of the listing; that function lives in src/unknown_221490.cpp, which this lane
// may not edit, so the function stays BLOCKED-BY 0x221810.
// score 101 (was 101): BLOCKED-BY 0x221810: LTCG inlines the class lookup function_221810 that retail calls out of line, which
// shifts the rest of the listing; with the call kept out of line (a #pragma inline_depth(0) pair around
// it inside the body, which DECOMPILING.md rules out) the score is 4: the no-distance path's flag set
// folds to a store (retail ors the byte), and the fade gain sum loads the distance gain first where
// retail loads the selected fade gain first. Not tried: /Ob1 for the file, which changes every function
// in it.
// Tried: one gain local stored after the if/else 35; decibels_sum with a by-value operand 128 (6 at site 2
// alone); the sum through decibels_sum instead of the local 6; 1000 - fade - time inside PIN 6.
// Depth zero 417, depth one 310, fade scope 310, shared attenuation 334, callback table 311.
// MiniMax H (11-11): no new form, no lower score (101); the body is unchanged, because the lookup of the
// object type is still expanded where retail calls it out of line and the depth pair that would keep it
// out of line is ruled out; 0x221810 lives in src/unknown_221490.cpp, which this lane may not edit.
// MiniMax E (11-11): no new form, no lower score (101); the lookup of the object type is still expanded by the
// compiler where retail calls it out of line, and that expansion shifts the rest of the listing; the depth pair
// that would keep it out of line is ruled out, so the difference stays here.
// Round 63 (m3 lane 2, fast): the lookup read as `((s_sound_promotion_view *)function_221810(...))->gain` (0x14) 101
// (same code); case 1's rotation rows through dot3f on a copied forward 365 (the lookup still expands, so the
// caller's inline count is not what decides it); fade gain sum written selected-first 101 (same code); the
// class-gain block ahead of the field_0/c/10 stores 107; the definition and class-table lookups in one expression 101. Ours
// expands the lookup in large callers (here, 0x128020, 0x128ca0, 0x127010, 0x189fe0) and calls it from small
// ones (0x124fc0, 0x125010); retail never expands it, which points at its file's build (avoid list, flags).
// Round 187 (m3 lane 4, fast with 0x221810): retail's call sits under one top-level flag test, as ours does, so call-site
// nesting does not explain the out-of-line call; keeping it out of line needs a noinline, pragma or flags change (all
// ruled out). Case 0's flag set after the gain store 232 (1196 bytes); case 0's gain as a ternary 206 (1177 bytes); case 0
// written first in the switch 101 (same code); the fade test's operands swapped 102; the elapsed-time test with its arms
// swapped 127 (1196 bytes).
// Round 235 (m3 lane 3, fast): the selected-fade sum as `*(real *)&local_24 = *(real const *)local_21 + *(real *)&local_24;` 101
// (same code: the operand order is rank-based), through decibels_sum 103, as an `s_decibels` sum into a new local 101; case 0's
// flag as `local_0->unknown0a = local_0->unknown0a | 1;` 101, through `g_4e6378[arg_0].unknown0a |= 1;` 100 (retail's
// `or byte ptr`, first difference +0x3c7; a mixed pointer/array read, match-only); the voice through `g_4e6378[arg_0]` at every
// use 117. The matched sibling 0x129790 keeps its six 0x221810 calls out of line without pragmas.
// score 101 (was 101): unchanged this round: our link-time inlining expands 0x221810 (src/unknown_221490.cpp) where
// retail calls it out of line; the first residual difference is the constant-forwarding fold `unknown0a |= 1`.
// MiniMax G (11-14): no new form, no lower score (101): re-measured in the batch; the 0x221810 lookup still expands
// here where retail calls it out of line, and the expansion still shifts the rest of the listing, so the case bodies
// start at other offsets.
// b16I (11-17) walk against retail, fast build on r852: every statement, field offset and branch sense already agreed;
// the only differing rows were the inlined 0x221810 lookup, case 0's flag byte and the fade sum's load order. Retail
// calls 0x221810 out of line and inlines no other helper, so the whole function takes the file-scope pair
// `#pragma inline_depth(0)` (DECOMPILING.md allows it around a whole function; src/damage.cpp 0x119280 has one), which
// also stops decibels_sum (two sites) and sound_definition_get (one site): they are written out, and the size is
// retail's 1152 with the fade sum's load order retail's too (score 1). Case 0's `local_0->unknown0a |= 1` folds to a
// store of 1 (the 0 above it is known); retail ors the byte (0x129ce6), and `g_4e6378[arg_0].unknown0a |= 1` there
// (pointer elsewhere) gives that: MATCH. Every use through the array 20. Fast check of this file's 76 functions plus
// caller 0x1293f0 and callees 0x12abe0 0x142700 0x1427f0 0x125060 0x188ea0 0x12ad30 0x2195f0 0x2197f0 0x12a6d0: no
// other score moved. Outside pieces: none changed (decibels_sum and sound_definition_get are only written out here).
#pragma inline_depth(0)
// @retail 0x129aa0
void function_129aa0(short arg_0, long *arg_1, s_looping_channel_spatialization *arg_2)
{
	s_sound_voice *local_0 = &g_4e6378[arg_0];
	s_sound_playback *local_1 = SOUND_PLAYBACK_GET(local_0->sound_index);
	s_type_12a1b0_spatial *local_2 = (s_type_12a1b0_spatial *)arg_2;
	local_0->unknown0b = local_0->unknown0a;
	local_0->unknown0a = 0;
	switch (local_1->location.audible)
	{
	case 1:
	case 2:
		{
			s_sound_listener *local_3 = &SOUND_SYSTEM->listeners[local_1->listener_index];
			s_sound_position local_5;
			vector3f local_4 = *g_4687a4;
			if (local_1->location.audible == 1)
			{
				sound_source_get_position((s_sound_location_source const *)&local_1->location, local_1->listener_index, &local_5.position);
				function_142700((transform4x3f const *)&local_3->velocity_scale, &local_5.position, &local_5.position);
				if ((byte)function_125060((s_sound const *)&local_1->location, local_1->definition_index))
				{
					transform4x3f const *local_18 = (transform4x3f const *)&local_3->velocity_scale;
					vector3f *local_7 = vector3d_decompress(local_1->location.spatial.compressed_forward, &local_4);
					real local_8 = local_7->i;
					real local_9 = local_7->j;
					real local_10 = local_7->k;
					local_4.i = local_18->forward.k * local_10 + local_18->forward.j * local_9 + local_18->forward.i * local_8;
					local_4.j = local_18->left.k * local_10 + local_18->left.j * local_9 + local_18->left.i * local_8;
					local_4.k = local_18->up.k * local_10 + local_18->up.j * local_9 + local_18->up.i * local_8;
				}
				function_1427f0((transform4x3f const *)&local_3->velocity_scale, &local_1->location.spatial.velocity, &local_5.velocity);
			}
			else
			{
				local_5.position = local_1->location.spatial.position;
				if ((byte)function_125060((s_sound const *)&local_1->location, local_1->definition_index))
					vector3d_decompress(local_1->location.spatial.compressed_forward, &local_4);
				local_5.velocity = local_1->location.spatial.velocity;
			}
			if (local_1->priority & 2)
			{
				local_2->field_18 = function_12ad30((s_sound const *)&local_1->location, (vector3f const *)&local_5.position, local_1->definition_index, &local_4);
				local_0->unknown0a |= 2;
			}
			else
			{
				local_2->field_18 = function_12ad30((s_sound const *)&local_1->location, (vector3f const *)&local_5.position, local_1->definition_index, &local_4);
				long class_gain = function_2197f0(local_2->field_18);
				real gain_sum = *(real const *)arg_1 + *(real const *)&class_gain;
				*arg_1 = *(long *)&gain_sum;
				local_0->unknown0a |= 1;
			}
			if (SOUND_FLAG(local_1->location.flags, 11))
				local_0->unknown0a |= 1;
			local_2->field_1c = *(vector3f *)&local_5.position;
		}
		break;
	case 0:
		/* retail ors the byte: it does not fold this into a store of 1 after the 0 above */
		g_4e6378[arg_0].unknown0a |= 1;
		if (SOUND_FLAG(local_1->location.flags, 8))
			local_2->field_18 = 0.0f;
		else
			local_2->field_18 = 1.0f;
		local_2->field_1c = *(vector3f *)g_468788;
		break;
	}
	local_2->field_14 = (local_0->unknown0a & 1) ? 0.0f : 1.0f;
	long local_11 = SOUND_SYSTEM->time;
	if (!local_0->unknown0b)
	{
		*(long *)local_0->unknown14 = 0;
		local_2->field_8 = *((local_0->unknown0a & 1) ? &g_440c48 : &g_440c4c);
		/* retail selects the gain's address, calling only when the bit is set */
		long local_19;
		local_2->field_4 = *((local_0->unknown0a & 2) ? (local_19 = function_2197f0(local_2->field_18), &local_19) : &g_440c4c);
	}
	else
	{
		if (local_0->unknown0b != local_0->unknown0a)
		{
			long local_26 = 1000 - *(long *)local_0->unknown14;
			*(long *)local_0->unknown14 = local_11 - PIN(local_26 - local_11, 0, 1000);
		}
		long local_13 = 0;
		long local_14 = 0xc2800000;
		if (*(long *)local_0->unknown14 > 0)
		{
			long local_15 = local_11 - *(long *)local_0->unknown14;
			if (local_15 > 1000)
				*(long *)local_0->unknown14 = 0;
			else
			{
				local_13 = function_12a6d0(1, (real)local_15, 1000.0f);
				local_14 = function_12a6d0(1, (real)local_15, -1000.0f);
			}
		}
		long local_16 = (local_0->unknown0a & 2) ? local_13 : local_14;
		local_2->field_14 = function_2195f0(*(real *)&local_16);
		local_0->unknown0b = local_0->unknown0a;
		local_2->field_8 = *((local_0->unknown0a & 1) ? &local_13 : &local_14);
		long const *local_21 = (local_0->unknown0a & 2) ? &local_13 : &local_14;
		long local_24 = function_2197f0(local_2->field_18);
		*(real *)&local_24 += *(real const *)local_21;
		local_2->field_4 = local_24;
	}
	local_2->field_0 = local_0->unknown0a;
	local_2->field_c = 0;
	local_2->field_10 = 0;
	if (SOUND_FLAG(local_1->location.flags, 11))
	{
		s_sound_definition *local_22 = (s_sound_definition *)g_4e3b44[local_1->definition_index & 0xffff].bytes;
		s_unknown_5c *local_23 = function_221810(local_22->promotion_index);
		real definition_sum = *(real const *)((byte *)local_23 + 0x14) + *(real const *)&local_2->field_8;
		local_2->field_8 = *(long *)&definition_sum;
	}
	if (!TEST_FIELD_BIT(local_1->source_updated) && local_1->source && local_1->source->spatialize)
	{
		s_type_12a1b0_spatial local_17 = *local_2;
		if (local_1->source->spatialize(local_1->object_index, local_1->definition_index, (s_sound_source_view const *)&local_1->marker, (s_sound_spatialization_view *)&local_17))
			*local_2 = local_17;
	}
}
#pragma inline_depth()

void function_21ec00(void);
void function_1293f0(void);
void function_21ee80(void);
void sound_cache_new_frame(void);

// @retail 0x125d60
void function_125d60(void)
{
	long local_0 = SOUND_SYSTEM->field_14_2;
	local_0 = GetTickCount() - local_0;
	if (g_4e6948 && g_4e6948->flag1120 && (real)local_0 > g_510c54->rate * 1000.0f)
	{
		s_sound_system_view *local_1 = SOUND_SYSTEM;
		local_1->unknown7c = true;
		if (!local_1->changing_pause)
		{
			local_1->changing_pause = true;
			if ((byte)sound_system_available())
			{
				function_21ec00();
				sound_system_update_time();
				sound_voices_update_chunks();
				function_1293f0();
				function_21ee80();
				local_1 = SOUND_SYSTEM;
			}
			sound_cache_new_frame();
			local_1->changing_pause = false;
		}
		local_1->unknown7c = false;
	}
}

void __stdcall function_1264c0(dword arg_0);

/* stops every playing sound with a 0.3 s fade, waits up to 300 ms for the fades, then
   shuts the sound system down and forgets the impulse sounds */
// @retail 0x1257b0
void function_1257b0(void)
{
	if (!SOUND_SYSTEM->unknown7b && SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		long local_0 = GetTickCount();
		s_record_pool *local_1 = g_4e637c;
		long local_2 = data_datum_index(local_1, function_16bc00(local_1, 0));
		if (local_2 != NONE)
		{
			do
			{
				function_126df0(0, NONE, local_2, 0.3f);
				local_2 = data_datum_index(local_1, function_16bc00(local_1, local_2 == NONE ? 0 : (local_2 & 0xffff) + 1));
			} while (local_2 != NONE);
			real local_4 = (real)local_0;
			local_4 += 300.0f;
			bool waiting = true;
			while (waiting)
			{
				if (GetTickCount() < local_4)
					function_125d60();
				else
					waiting = false;
			}
		}
	}
	function_1264c0(0);
	SOUND_SYSTEM->enabled = false;
	if (g_502110)
		record_pool_release_all((s_record_pool *)g_502110);
	if (g_51ebd8)
		record_pool_release_all((s_record_pool *)g_51ebd8);
	g_51ebd4 = NULL;
	function_191270();
	for (short impulse = 0; impulse < 2; impulse++)
		SOUND_DRIVER_GLOBALS->impulse_ids[impulse] = NONE;
}

struct s_looping_channel_properties;
struct s_looping_effect_playback;
struct s_looping_impulse_parameters;
void function_12a1b0(short arg_0, s_looping_track_sound *arg_1, s_looping_channel_spatialization const *arg_2, s_looping_channel_properties *arg_3);
void function_21f8a0(long arg_0, s_looping_channel_properties const *arg_1, s_looping_effect_playback const *arg_2);
void function_21fa80(long arg_0, s_looping_channel_properties const *arg_1, s_looping_effect_playback const *arg_2, bool arg_3);
void __stdcall function_21f720(s_looping_impulse_parameters const *arg_0);

struct s_128ca0
{
	dword field_0;
	long field_4;
	real field_8;
	long field_c;
	byte field_10[0x1c];
	long field_2c;
	dword field_30;
	short field_34;
	byte field_36[0x48 - 0x36];
	byte field_48[0x420];
	byte field_468[0x10];
};

// MATCH (was 48): arg_1 is taken as the decibels value it is (the caller 0x1293f0 passes the same bits), the gain sum
// and the 0x1251e0 result stay s_decibels, the count is a char set to NONE (the playback byte's own type), and the
// channel index is read from g_4e6378 at both channel calls as the sibling 0x21c400 does. Builds on M3 lane 8 r245's
// lead (17, with the char count). Gemini lane GA r35.
// @retail 0x128ca0
void function_128ca0(short arg_0, s_decibels arg_1, s_looping_channel_spatialization const *arg_2)
{
	s_sound_voice *local_0 = &g_4e6378[arg_0];
	s_sound_playback *local_1 = SOUND_PLAYBACK_GET(local_0->sound_index);
	s_sound_definition *local_2 = sound_definition_get(local_1->definition_index);
	s_128ca0 local_3;
	local_3.field_0 = 0;
	memset((byte *)&local_3 + 4, 0, 0x2c);
	local_3.field_30 = 0;
	memset((byte *)&local_3 + 0x34, 0, 0x444);
	s_sound_playback_parameters *local_4 = &SOUND_GLOBALS_DEFINITIONS->playback_parameters[local_2->playback_index];
	real local_17 = local_1->location.scale;
	short const *pitch_bounds = &local_4->pitch_lower;
	real lower = (real)pitch_bounds[0];
	real local_5 = ((real)pitch_bounds[1] - lower) * local_17 + local_1->pitch + lower;
	s_decibels gain_sum = *(s_decibels *)&local_1->location.unknown08 + (*(s_decibels *)&local_1->gain + arg_1);
	s_decibels local_6((dword)function_1251e0(local_2, *(long *)&gain_sum, local_17));
	function_12a1b0(arg_0, (s_looping_track_sound *)local_1, arg_2, (s_looping_channel_properties *)&local_3);
	s_sound_pitch_range *local_7 = &SOUND_GLOBALS_DEFINITIONS->pitch_ranges[local_2->pitch_range_base + local_1->pitch_range_index];
	s_sound_permutation const *local_8 = &SOUND_GLOBALS_CHUNKS->permutations[local_7->first_permutation + local_1->permutation_index];
	local_3.field_34 = 0;
	local_3.field_2c = local_1->effect_index;
	local_3.field_8 = local_5 - (real)SOUND_GLOBALS_DEFINITIONS->pitch_bounds[local_7->bounds_index].unknown00;
	if (local_1->priority & 2)
	{
		/* retail calls the promotion lookup here */
#pragma inline_depth(0)
		s_unknown_5c *local_9 = function_221810(local_2->promotion_index);
#pragma inline_depth()
		real local_10;
		if (local_1->effect_index != NONE)
		{
			s_sound_controller_view *local_11 = (s_sound_controller_view *)((s_record_pool *)g_51ebd8)->data + (local_1->effect_index & 0xffff);
			local_10 = local_11->unknown04 != NONE ? ((real *)((byte *)local_11 + 0xc))[local_1->listener_index] : 0.0f;
		}
		else
			local_10 = function_12a9d0(local_1->listener_index, &local_1->location.spatial);
		local_3.field_8 += *(real *)((byte *)local_9 + 0x48) * ((s_type_12a1b0_spatial const *)arg_2)->field_14 * local_10;
	}
	if (!(bool)((local_1->flags >> 9) & 1))
	{
		s_decibels local_12;
		local_12 = s_decibels((real)local_8->gain);
		local_12 = local_12 + local_6;
		local_3.field_c = decibels_pin(*(long *)&local_12);
		function_21f8a0(g_4e6378[arg_0].channel_index, (s_looping_channel_properties *)&local_3, (s_looping_effect_playback *)local_3.field_48);
		function_21f720((s_looping_impulse_parameters *)local_3.field_468);
		sound_voice_queue_chunk(arg_0, local_8, local_1->chunk_index);
		char count = NONE;
		if (local_1->effect_index != NONE)
		{
			s_sound_controller_view *local_13 = (s_sound_controller_view *)((s_record_pool *)g_51ebd8)->data + (local_1->effect_index & 0xffff);
			if (local_13->unknown04 != NONE)
			{
				count = local_13->synch_count;
				local_13->synch_count--;
				local_13->synch_playback = false;
			}
			local_1->unknown03 = count;
		}
		local_1->flags |= 0x200;
	}
	else if (local_0->permutation)
	{
		s_decibels local_15;
		local_15 = s_decibels((real)local_0->permutation->gain);
		local_15 = local_15 + local_6;
		local_3.field_c = decibels_pin(*(long *)&local_15);
		function_21fa80(g_4e6378[arg_0].channel_index, (s_looping_channel_properties *)&local_3, (s_looping_effect_playback *)local_3.field_48, true);
	}
	if (!TEST_FIELD_BIT(local_1->flag6))
	{
		if (TEST_FIELD_BIT(local_1->flag3) && !local_0->next_permutation && (byte)function_125e60((s_looping_track_sound *)local_1))
		{
			sound_voice_queue_chunk(arg_0, local_8, local_1->chunk_index);
			local_1->flag3 = false;
		}
		if (!TEST_FIELD_BIT(local_1->flag3))
		{
			short next_chunk = (short)function_219290((s_permutation_group *)local_8, local_1->chunk_index);
			if (next_chunk != NONE)
			{
				sound_playback_set_chunk(local_0->sound_index, local_1->definition_index, local_1->pitch_range_index, local_1->permutation_index, next_chunk);
				function_125e60((s_looping_track_sound *)local_1);
				local_1->flag3 = true;
			}
			else
			{
				flags_set_bit(&local_1->flags, 6, true);
				function_12a420(arg_0);
			}
		}
	}
}

struct s_sound_driver_channel_usage;
void __stdcall function_21f360(s_sound_driver_channel_usage *arg_0);
void function_21c400(short arg_0, real arg_1, s_looping_channel_spatialization const *arg_2);

// @retail 0x1293f0
void function_1293f0(void)
{
	s_sound_system_view *local_0 = SOUND_SYSTEM;
	long local_1 = function_2197f0(local_0->master_fade);
	function_21f360((s_sound_driver_channel_usage *)local_0);
	for (long local_2 = 0; local_2 < SOUND_SYSTEM->voice_count; local_2++)
	{
		s_sound_voice *local_3 = &g_4e6378[(short)local_2];
		if (local_3->sound_index == NONE || local_3->stream_reset)
			continue;
		s_sound_playback *local_4 = SOUND_PLAYBACK_GET(local_3->sound_index);
		long local_5 = function_12a810(local_3->sound_index);
		long local_9 = local_5;
		if (*(real *)&local_9 + *(real *)&local_4->location.unknown08 <= -64.0f)
		{
			s_sound_playback *local_6 = SOUND_PLAYBACK_GET(local_3->sound_index);
			if (TEST_FIELD_BIT(local_6->fading) && local_6->fade_start_time > local_6->fade_end_time)
			{
				function_127320(local_3->sound_index, 4);
				local_3->sound_index = NONE;
				continue;
			}
		}
		s_sound_playback *local_7 = SOUND_PLAYBACK_GET(local_3->sound_index);
		if (TEST_FIELD_BIT(local_7->fading) && local_7->fade_end_time > local_7->fade_start_time && SOUND_SYSTEM->time >= local_7->fade_end_time)
			flags_set_bit(&local_7->flags, 7, false);
		if (local_3->channel_index == NONE)
			continue;
		s_type_12a1b0_spatial local_8;
		function_129aa0((short)local_2, &local_5, (s_looping_channel_spatialization *)&local_8);
		*(real *)&local_5 = *(real *)&local_5 + *(real *)&local_1;
		if ((1 << SOUND_PLAYBACK_GET(local_3->sound_index)->state) & 0x1e)
			function_21c400((short)local_2, *(real *)&local_5, (s_looping_channel_spatialization *)&local_8);
		else
			function_128ca0((short)local_2, *(s_decibels *)&local_5, (s_looping_channel_spatialization *)&local_8);
		if (!TEST_FIELD_BIT(local_4->source_updated) && local_4->source && local_4->source->proc2)
			local_4->source->proc2(local_4->object_index, (long)local_4->source_data, local_4->definition_index, local_4->pitch_range_index, (long)local_3->permutation, *(long *)&local_3->unknown10);
	}
}

long function_155760(long arg_0);
bool function_14ddc0(long local_player_index);
long function_14de70(long local_player_index);
void function_caf60(long arg_0, point3f *arg_1);
void function_11d6a0(quaternionf *arg_2, vector3f const *arg_0, vector3f const *arg_1);
void function_11d950(quaternionf const *arg_0, quaternionf const *arg_1, quaternionf *arg_2, real arg_3);
extern quaternionf *g_4687cc;
extern const s_sound_driver_reverb g_44a2a0;
void function_220790(s_sound_listener const *arg_0);

struct s_127401
{
	point3f field_0;
	s_location field_c;
	vector3f field_14;
	vector3f field_20;
	vector3f field_2c;
};

struct s_127402
{
	s_sound_driver_reverb const *field_0;
	s_sound_driver_occlusion field_4;
	real field_14;
};

struct s_127403
{
	point3f field_0;
	vector3f field_c;
	vector3f field_18;
	vector3f field_24;
	long field_30;
	s_127402 const *field_34;
};

PRIVATE inline void function_1275d8(quaternionf const *arg_0, vector3f const *arg_1, vector3f *arg_2)
{
	real local_0 = 2.0f * arg_0->w * arg_0->w - 1.0f;
	real local_1 = 2.0f * (arg_0->j * arg_1->j + arg_0->k * arg_1->k + arg_0->i * arg_1->i);
	real local_2 = 2.0f * arg_0->w;
	arg_2->i = (arg_0->j * arg_1->k - arg_0->k * arg_1->j) * local_2 + arg_0->i * local_1 + local_0 * arg_1->i;
	arg_2->j = (arg_0->k * arg_1->i - arg_0->i * arg_1->k) * local_2 + arg_0->j * local_1 + local_0 * arg_1->j;
	arg_2->k = (arg_0->i * arg_1->j - arg_0->j * arg_1->i) * local_2 + arg_0->k * local_1 + local_0 * arg_1->k;
}

// MiniMax E (11-20): 0x127400 484 -> 432: the listener transform's three left components are stored in reverse order
// (k, j, i), which is the order retail emits the cross product's stores in; the body is 2312 bytes against retail's 2290.
// Review (m3, 11-20): not kept: the three stores in another order is a statement-order change, kept only on a
// byte match; code back to i, j, k (484). Lead: the k, j, i order gives 432.
// MiniMax B (11-20): no new form, no lower score (484): our frame is 0x130 against retail's 0xe8, the fallback reverb is copied into a 48-byte stack block where retail reads the existing table, and 0x16f3a0, 0x1420f0 and 0x11c120 still expand here although retail calls them out of line; their noinline declarations live in other files.
// score 336 (was 466): one note; the older score lines below now read "Earlier (535)". Kept in GD r13: reading
// arg_0->i/j/k/w directly in function_1275d8 without the four rotation_* copy locals (frame 0xe8, 2297/2290 B,
// 538/538 instructions, masked 112, all 87 peers MATCH on plain check). Still different: the 0x155760 result is still
// spilled to [esp+0x80] while NONE holds EBX across the player arm (retail keeps the result in EBX, NONE in ESI over
// loop head + else only, and compares with immediates), forward/up swap [esp+0x10]/[esp+0x1c], the rotate [esi]
// multiply operands and XMM homes, and the folded scale test / velocity rows.
// MiniMax H (11-19): no new form, no lower score (535): the frame stays 0x134 against retail's 0xe8 because the fallback reverb is copied to the stack here while retail reads the existing const, and 0x16f3a0, 0x1420f0 and 0x11c120 are still expanded where retail calls them out of line.
// MiniMax I (11-19): no new form, no lower score (535): our frame is still 0x134 against retail's 0xe8 and our null test of the global still comes before the register saves where retail's comes after, so the rest of the rows follow from that frame; 0x16f3a0, 0x1420f0 and 0x11c120 still have to stay out of line and live in other files. BLOCKED-BY 0x16f3a0, 0x1420f0 and 0x11c120.
// Earlier (535): MiniMax I (11-16, round 2): no new form, no lower score: our frame is 0x134 against retail's
// 0xe8, so 0x4c bytes of locals are ours alone, and our null test of the global comes before the register saves where
// retail's comes after; the rest of the rows follow from that frame. Body unchanged.
// MiniMax E (11-15): no new form, no lower score (535): the call boundaries agree with retail's (0x155760 twice, 0xcaf60, 0x11d6a0, 0x11d950, 0xba1d0, 0x11bed0 and 0x220790), so what is left is the frame (0x130 against retail's 0xe8) and the native rotation, environment and listener-index homes. BLOCKED-BY 0x16f3a0, 0x1420f0 and 0x11c120, which have to stay out of line and live in other files.
// MiniMax C (11-15): no new form, no lower score (535): the body stands as found.
// MiniMax H (11-12): no new form, no lower score (535); retail still expands 0x1420f0 and 0x11c120, which carry noinline declarations on main.
// MiniMax C (11-14): no new form, no lower score (535): the frame is still 0x134 against retail's 0xe8 and
// 0x16f3a0, 0x1420f0 and 0x11c120 are still expanded where retail calls them out of line; keeping them out of line
// needs declarations in other files, which this lane may not edit.
// Earlier (535): Frame 0x130 versus 0xe8; native rotation, environment and listener-index homes remain.
// MiniMax E (11-16): no new form, no lower score (535); the frame is 0x130 against retail's 0xe8 and the native
// rotation, environment and listener-index homes stay ours; the fallback reverb's constant lives in another file and
// the three callees have to stay out of line.
// MiniMax B (11-11): no new form, no lower score (535); the body is unchanged, and the forms listed above are exhausted.
// MiniMax C (11-11): no new form, no lower score (535); our frame is 0x134 against retail's 0xe8, the fallback reverb constant's linkage lives in another file, and every form tried here lengthens the body and regresses.
// MiniMax E (11-11): no new form, no lower score (535); the frame is still 0x134 against retail's 0xe8 because the
// fallback reverb is copied to the stack here while retail reads the existing const, whose declaration is in
// another file; the state pointer, the counter register and the anchor offsets still differ.
// MiniMax G (11-11): no new form, no lower score (535): retail's frame is 0xe8 bytes and ours 0x134, so every stack reference is out, and retail tests the pointer against zero with cmp eax, edi where we test eax alone; our body is nine bytes longer than retail's 2290.
// MiniMax D (11-10): 535 (was 554): the blend factor is read from [ebx+0x40] at each use and the state's base components are named locals, so the interpolation matches retail's instruction order; still different: the frame 0x134 against retail's 0xe8 (the fallback reverb is a 48-byte stack copy here while retail reads the existing const g_44a2a0, whose internal linkage is in another file), the loop counter in ebx against retail's edi, the state pointer masked with and against retail's cmovne, ebp anchored at +7 against retail's +0x20; the counter declared before the null test 547, the state pointer as a named local 545, the inverted test 535, the local player helpers 0x14ddc0/0x14de70 called 609/625 (they stay calls here), all restored; the permuter's best variant (the entry branch inverted, which puts the skip path first as retail has it, with a dword local and the split load) aligns 18 more instructions but is 24 bytes longer, so it scores 535 and the inversion alone 533, below the threshold, and stays restored.
// MiniMax S (11-10): no new form, no lower score (554); the frame is 0x130 against retail's 0xe8 because the fallback reverb is a 48-byte stack copy here while retail reads the existing const g_44a2a0, which needs a declaration outside this file; a file-static copy of the same data removes the copy and the frame with it but takes 218 bytes off the length, so the differing count stays 535 and the plain score rises to 734; the two entry bytes, the rotation call's registers and the listener records still differ.
// MiniMax R (11-01): retail's 0x11d6a0 call still sets edx, ecx, eax where ours sets edx, eax, ecx;
// the callee's own file is not mine, so the order cannot be produced from here.
// b2F (11-06) walk against retail, no logic difference found (statements, fields, offsets, conditions and callees agree). Calls the
// existing location_point_in_zone_inline (location_zones.h; it was written out here) 555 (535 + 20); player state as
// &g_4e9bd4[i].state 554. The listener query stays short, since retail tests it as 16 bits (below); as a long 553. The zone call assigned straight to unknown07 560.
// Retail differences that remain (not behaviour): the fallback reverb is the const g_44a2a0 at 0x127b70/0x127bd9, not a stack copy
// (extern in 21e330.cpp + use here 734, frame gone, 2091 bytes); loop head is 0x14ddc0/0x14de70 inlined (calling them 651);
// 0x16f3a0 inlined for the cmovne at 0x1274d7-0x1274e3 (calling it 576, stays a call); retail re-reads [ebx+0x40] per use and tests
// the 0x155760 result as 16 bits (test bx, bx at 0x127502; the result is 0..3).
// Const reverb 551; outer records 551; shared cross product 635; direct blend reads 555; entry counter 552.
// Output-before-inputs callee order 551 (callee 15 to 11); all call argument roles preserved.
// Static const fallback 727 (frame 0xec); spatial role names 551; long success workspace 551;
// short listener counter 581; outer spatial workspace 551; interpolated point setter 615;
// position-zero setter 616.
// Quaternion input values 535 kept (plain, frame 0x130); vector input values 647; both input sets 1057; entry
// quaternion 551; entry queried position 551.
// Weighted cross terms 596; projection products 596; scaled-input terms 590; rotation subtotals 596;
// vector-first publication 535 (fast); all restored.
// Shared handle query 575; complete rotation outputs 1050; quaternion cross helper 1050; unsigned listener ordinal 557; plain environment cursor 649; positive entry scope 535 (fast); all restored.
// Native quaternion-reference 535; quaternion-value 992; vector-reference 535; vector-value 1011;
// both references 535; both values 956; quaternion/output references 535; value inputs/output reference 956.
// Round 160: Rotation scale declaration orders 0/2/1 583, 1/0/2 589, 1/2/0 589, 2/0/1 586, 2/1/0 1050;
// quaternion acquisitions w/i/j/k 538 and k/j/i/w 545; native scale-home names 535. Original quaternion
// snapshots, expressions, helper contract and body restored.
// Rotation output orders ikj/jik/jki/kij/kji 545/560/554/541/550;
// uniform projection/scaled-input/cross-scale multiply operand orders 535/535/535.
// publication aggregate 535; fallback entry lifetime 558; aggregate entry lifetime 558; environment
// observations 537; listener observations 586; record observations 619; aggregate record observations 619;
// forced existing rotation 535. All restored.
// Placement/environment status byte-bool, word-bool, bool-byte, bool-word, byte-byte, byte-word, word-byte,
// word-word; then five remaining complete quaternion/input/output formal orders:
// 535/535/535/554/535/554/535/554/560/568/568/560/535 (fast); all restored.
// Round 56: retail reads the default reverb from the existing const g_44a2a0 (0x48 bytes: our
// frame excess) and inlines 0x14ddc0/0x14de70 (the `i != NONE` and `setne cl` player test),
// 0x16f3a0 (the `cmovne` state pointer) and has the fallback copy in both arms. g_44a2a0 (made
// extern in sound_driver.h) 760 (fast; frame 0xe8, 2065 bytes); with the three helpers and the
// fallback in both arms 583 (frame 0xe0, 2243 bytes, aligned 650 -> 621; 0x16f3a0 stays out of
// line and the first 0x155760 call sinks); plus an `inline` redeclaration of 0x16f3a0 583;
// g_44a2a0 with only the helper loop head 637; the helper loop head alone 597. All restored.
// Native rotation return, pointer/quaternion-value/vector-value/both-value inputs 1009/948/965/912;
// those native returns with the existing fallback constant 1217/1162/1176/1126. All restored.
// Round 364: raw cross parts at each row/before outputs/before coefficients
// 535/1050/1050; named dot parts 544; with those raw-cross boundaries
// 542/1050/1050; joint entry coefficient declarations 1050. Original helper restored.
// Round 219: native rotation/left/rotation+left setters 1050/647/986; velocity setter 543;
// rotation+velocity 1045; left+velocity 646; all 986; with interpolated point setter 986. Original
// restored.
// Round 221: original native fallback copied from the existing immutable object by aggregate/library,
// each with aggregate/library occlusion and field/aggregate publication: 739 each, 2085 bytes.
// All eight restored; original helper and stack fallback retained; temporary declaration removed.
// Round 154 (fast): existing 0x16f3a0 getter for the state pointer 537 (aligned 486 -> 482); the
// fallback asking the getter again 543; getter plus 0x14ddc0/0x14de70 at the loop head 555 (aligned
// 461); that plus the existing const g_44a2a0 (extern in sound_driver.h) 719 (frame 0xe0, 2106 bytes,
// aligned 410); plus the fallback getter 747. Retail evaluates the inlined 0x16f3a0 cmov again in its
// second fallback copy and inlines 0x1420f0/0x1427f0; BLOCKED-BY 0x16f3a0 (noinline for its callers).
// Round 389: query directly into the final point 563; first/second/both rotations in place
// with complete vector snapshots 1030/1035/1008; query reuse with those graphs 1042/1047/1020;
// complete reuse with native output-pointer return 1020. Original distinct workspaces restored.
// Round 259: existing rotation output pointer/reference results, pointer/reference output
// formals and ordinary/forced expansion: eight forms 535 each. Original helper restored.
// Round 194: shared zone result/local/direct/entry 555/554/555; native player-state member 535;
// shared zone plus native member 555; with complete blend reads 582; with source-state reads 836;
// both complete observations 799. Original result, source pointer and body restored.
// Round 164: state pointer sunk into the branch and recomputed in the fallback 598; with 0x16f3a0
// calls 553; fallback in both arms 633, with 0x16f3a0 calls 706, plus 0x14ddc0/0x14de70 at the loop
// head 740 (retail's loop head, aligned 426 -> 402).
// Round 609: existing fallback constant plus complete listener/player/environment lvalue identities,
// seven subsets and the actual entry lvalue, 760 each (2065 bytes, frame 0xe8). NOT kept: native frame alone
// leaves early saves, loop/helper expansion and record homes different; original body and constant linkage restored.
// Round 400: shared zone predicate with original/direct publication, then
// existing cross, point setter and both boundaries: 555/554/643/640/609/610/640/637.
// NOT kept: every form regresses and lengthens; original predicate, helper
// calls, includes and complete body restored. Frame excess remains.
// Native player-array cursor, ordinal for/while 566/566; cursor bounds with retained
// ordinal for/while 573/573; derived ordinal for/while/ordered bound 557/557/557;
// cursor increment with ordinal bound 567. Original traversal restored.
// Round 235 (m3 lane 3, fast): retail also expands 0x1420f0 (the listener frame rows) and 0x11c120; both, like 0x16f3a0, have
// noinline declarations on main. The velocity rows through the existing 0x1427f0 668 (2157 bytes: it stays a call); the loop
// head's player index through 0x14de70 alone 625 (2381); `SOUND_SYSTEM->listeners + local_0` 535 (same code); a short loop index
// 624 (2385; close to the listed short listener counter); the state pointer declared after `local_12` 535 (same code); the
// cluster index stored before the leaf index 535 (same code); 0xba1d0's velocity call right after 0xcaf60 534 (a call moved by
// score, not kept); the blend factor read ahead of the 0xcaf60 call 559 (2328).
// MiniMax G (11-14): no new form, no lower score (535): the frame is still 0x130 against retail's 0xe8 and 0x16f3a0,
// 0x1420f0 and 0x11c120 still have to stay out of line, and their noinline declarations live in other files; the
// forms tried for the frame and the three helpers are in the notes below and none of them lowered the score.
// MiniMax D (11-15): no new form, no lower score (535): the frame is still 0x130 against retail's 0xe8, and 0x16f3a0,
// 0x1420f0 and 0x11c120 still have to stay out of line, which their noinline declarations in other files decide.
// MiniMax A (11-18): no new form tried this round, no lower score (535): the frame is still 0x130 against retail's
// 0xe8, and 0x16f3a0, 0x1420f0 and 0x11c120 still have to stay out of line; their noinline declarations live in
// other files: BLOCKED-BY 0x16f3a0, 0x1420f0 and 0x11c120.
// Earlier (535): unchanged this round: the frame is 0x130 against retail's 0xe8 and 0x16f3a0, 0x1420f0 and
// 0x11c120 still have to stay out of line, and their noinline declarations live in other files.
// MiniMax G (11-18): no new form, no lower score (535): the frame is still 0x130 against retail's 0xe8 and 0x16f3a0,
// 0x1420f0 and 0x11c120 still have to stay out of line, and their noinline declarations live in other files.
// BLOCKED-BY 0x16f3a0, 0x1420f0 and 0x11c120.
// Earlier (535): unchanged this round: 0x16f3a0, 0x1420f0 and 0x11c120 have to stay out of line, and their
// noinline declarations live in other files.
// MiniMax A (11-17): no new form tried this round, no lower score (535): the frame is 0x130 against retail's 0xe8 and 0x16f3a0, 0x1420f0 and 0x11c120 have to stay out of line; their noinline declarations live in other files. BLOCKED-BY 0x16f3a0, 0x1420f0 and 0x11c120.
// M3 lane 13 r124 (fast, plain at the kept steps; the 22 functions of src/unknown_21e330.cpp, 0x14ddc0, 0x14de70,
// 0x126df0 and 0x220790 MATCH throughout): the loop head through the existing 0x14ddc0/0x14de70 pair (both expand here)
// 604 (2389 B); plus the fallback reverb read from the existing const g_44a2a0 (external at its definition) 617
// (2178 B); plus retail's two fallback copies with the state pointer formed in each arm (the success flag gone) 499;
// plus the state pointer in 0x16f3a0's own if-form (retail's cmovne) 505; plus the 0x1fc short read at its two uses
// 500 (plain 500); plus the velocity rows through a `transform4x3f const *` view of the listener (the file's idiom)
// 514 (retail's scale test then survives); plus the transform's stores through the same view 484 (kept, plain 484;
// the test folds again). Also: the player index fetched ahead of the 0x14ddc0 test 579. Diagnostics on the spilled
// result (none gives it a register): on the 514 form, the else arm's NONE stores replaced 576 (the state cursor then
// takes EBX), the result as long 541, declared ahead of the player record 514; on the 484 form, read twice 557, passed
// through an inline predicate 734. On the 484 form: the rotate helper written with 0x11cb00's rotate-point terms 503;
// the helper's factor 2 placed as retail computes it (`w * w * 2`, `(...) * 2`, `w * 2`) 484 (same code); the transform
// view declared at the top of the listener block 519; the state pointer as the old ternary 521; one state pointer at
// the block top for both arms 566.
// MiniMax C (11-20): no new form, no lower score (484): the frame is 0xec against retail's 0xe8, the channel pointer is
// `lea ebp,[edx+0xb8]` against retail's [edx+0xa8] (a header offset this lane may not change), the unit index sits at
// [esp+0x6c] against retail's [esp+0x34] and the -1 constant is held in ebx against retail's esi.
// M3 lane 16 r167 (H2M fast with 0x220790, matched throughout; control 484; body unchanged). Reading: this build's NONE
// in EBX is one constant register for the loop-top player test, every NONE compare of the then-path (unit index, both
// state-global tests, the parent index, the 0x1fc short) and the else arm's two stores, so the 0x155760 result has no
// register left and is spilled (the frame's extra dword); retail's -1 (ESI) serves only the loop-top test and the else
// arm, compares in the then-path with immediates and gives that result EBX. The leaf and cluster written once after the
// if/else from locals initialised to NONE at the loop top (long and short) 543 (2270 B: retail's head, the result in
// EBX and `cmp esi, -1`, but two NONE registers and frame 0xe4), the same with a long cluster local 543; the location
// local itself initialised to NONE at the loop top and copied after the if/else 531 (2284 B); the else arm as one
// chained assignment 484 (same code); the loop head as `function_14de70(...) != NONE` 530 (2298 B). MiniMax E's left
// rows k, j, i re-measured 432 (the anchor stays +0xb8; not kept, a statement order).
// M3 lane 7 r220 (H2M_FAST with 0x220790, MATCH unless noted; control 484, difflib-aligned rows [471]). Rotate helper:
// its four quaternion locals dropped (fields read at each use) 488 at 2310 B [461]; declared j, k, w, i 484 (same code);
// k, j, w, i 490 at 2312 B [494]; w, j, k, i 446 at 2323 B [486] (a declaration order, not kept; the body moves further
// from retail's length); only w named 491 at 2314 B [461]; only i, j, k named 481 at 2305 B [471]; only i named 485 at
// 2307 B [459]; only j and k named 1049 at 1726 B (the helper is then called, not expanded). Loop head: the unit index
// declared at the loop top as NONE and assigned in the player arm 484 (same code); the player index the same way 484
// (same code); the else arm's cluster store first 484 (same code). The location declared at the loop top with both fields
// NONE and one pair of listener stores after the if/else 531 at 2284 B [538]; the same with the stores kept in both arms,
// the else arm reading the location, 525 at 2294 B [519]: retail's `or esi, -1` head and immediate compares in the player
// arm appear, but the location's two NONE stores are emitted at the loop top, the 0x155760 result is still spilled and EBX
// goes to the player-state cursor that retail keeps in memory.
// M3 lane 8 r245 (H2M_FAST with 0x220790 and 0x125b40, MATCH; control 484). Allocator reading: ours keeps the loop-top
// NONE as one candidate over the whole player arm (EBX, also serving its 16-bit compares), and the 0x155760 result (one
// def, one test) never gets a positive weight, so it is spilled; retail's -1 serves only the loop-top test and the
// else arm, and the result takes EBX. Retail keeps the scale test because it copies the forward and up rows through
// pointer temporaries. A forced-ranking search over single decisions finds nothing below 453. Forms: the 0x1fc short
// read once into a named local 510 (2331 B); the left row written in 0x1420f0's own statement form (k, j, i with its
// two `-=` steps through a vector3f) 453 (2336 B; LEAD, not kept: it reshapes the written-out helper body and moves
// away from retail's length); the position cleared with real_point3d_set first 524 (2342 B); the early return as one
// guarded block 484; the scale stored after the forward copy 484; the state pointer non-const 484; the object
// pointers as `byte const *` 484 (same code each). Body unchanged.
// M3 lane 4 r283 (H2M_FAST; control 484, difflib-aligned 471, register-masked 371). Allocator reading: the 0x155760
// result's first-pass weight is -6 (its def and its test against the five blocks it spans, the unit-fetch block with
// eleven referenced candidates the heaviest), so it stays uncoloured and NONE takes EBX over the player arm. The state
// pointer set up ahead of the unit fetch in the success arm 518 (2292 B, aligned 451, masked 363: the frame becomes
// retail's 0xe8, the result takes ESI and the player arm compares with immediates, but the loop head loses its NONE
// register and the cmov moves into the unit fetch; a statement order, match-only); the velocity rows through x, y, z
// scalars as 0x1427f0 reads them 474 (2278 B, aligned 447, masked 302; frame 0xe8, the result still spilled, the scale
// test still folded; not kept: the helper's body as scalar locals); both together 533; the state pointer with
// 0x16f3a0's own index test 484 (same code: the test folds); the state pointer assigned in an if/else 526, in both arms
// 521; 0x155760 returning short (its long result narrowed at the return) with this caller's cast dropped 519 (2336 B;
// 0x155760 itself 2). 0x1427f0 and 0x1420f0 are defined in a file built /Ob1, so neither can expand here: the velocity
// rows as a 0x1427f0 call 672 (2139 B, a call); that call with `inline` on 0x1427f0's definition 481 (2272 B, frame
// 0xe8, the scale test still folded) but 0x210770 drops from its match to 48, so not kept. Retail's scale test comes
// back when the position is cleared through the existing real_point3d_set (0x1420f0's own statement; re-measured 524,
// 2342 B). LEAD (match-only: the velocity rows in 0x1427f0's scalar form): those two together 465 at 2294 B (aligned
// 353, masked 279; frame 0xe8, scale test kept, the result still spilled); with the state pointer ahead of the unit
// fetch 529 (aligned 352, masked 257); with the left row in 0x1420f0's own statement form 543, or stored k, j, i 441
// (2315 B, aligned 337, masked 291). Body unchanged.
// M3 lane 6 r268 (fast screen with 0x220790 and 0x125b40, MATCH each run; control 484; body unchanged). The listener
// pointer is a reduced induction pointer: retail starts it at the listener's +0x20 (`lea ebp, [edx + 0xa8]`), this
// build at +0x30 (+0xb8), so every listener displacement differs by 0x10; dropping the dead position clears (a
// diagnostic only, retail keeps them) moves the start to +0x14 (478), and the left row stored k, j, i (the listed 432
// lead, re-measured 432 at 2312 B) leaves it at +0x30. Forms: the state pointer through the existing 0x16f3a0 getter in
// both arms 541 (2286 B: the getter stays a call); the fallback's two NONE stores chained 484 (same code); the up copy
// after the position stores 484 (same code); the zone test through the existing 0x11c120 function 583 (2186 B, called).
// M3 lane 7 r253 (fast screens with 0x220790 and 0x125b40, both MATCH; control 484, 471 rows differing when the
// listings are aligned). Kept: the listener's left axis through the existing cross3f (up x forward, as 0x109a00 forms a
// transform's left) 472, aligned 333: the listener pointer is a reduced induction pointer and now starts at retail's
// +0x20 (`lea ebp, [edx + 0xa8]`), so every listener displacement in the loop is retail's. The same through
// cross3f_staged 472 (same code). On the kept form: the position cleared through the existing real_point3d_set 493 (2325
// B, aligned 307); the velocity rows in 0x1427f0's scalar form (its body written out, a lead only) 478 (2307 B, aligned
// 259), with real_point3d_set too 484 (aligned 255); the state pointer set up ahead of the unit fetch 490 (2311 B); the
// zone test stored straight into the listener byte with no named bool 470 (2314 B, aligned 292; a 2-point gain, not
// kept), with the scalar velocity rows 466 (2303 B, aligned 243), with real_point3d_set as well 472 (aligned 239). Left:
// retail's inline copies of 0x1420f0 and 0x1427f0 (its scaled velocity stays in XMM1 to XMM3 where this body scales the
// local in memory), the 0x155760 result spilled with NONE in EBX, and the rotate helper's operand orders.
// M3 lane 1 r193 (fast screens with 0x220790 and 0x125b40, MATCH; control 472). Allocator reading (own words): the
// 0x155760 result's first-pass weight is -6 (+28 at its call, +8 at its test, -42 over the five blocks between, the
// unit/state block with eleven referenced values costing -22), so it is spilled. Forms: the rotate helper's quaternion
// reads in j, k, i, w order 472 and in w, j, k, i order 472 (same code each); the result as a `long` local tested as
// `(short)local_4 != 0` 462 (2304 B, still spilled; a width cast on a comparison, lead only), as a plain `long` 497; its
// narrowing as an implicit conversion 472 (same code). Body unchanged.
// M3 lane 14 r186 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 472). Ledger (own words): the
// 0x155760 result totals -6 (B6, the unit and state block, costs it 22 at eleven candidates); a forced-ranking search
// raising it to 11 or 17 changes nothing (472), and only ranking it first gives retail's 0xe8 frame, at 484 (first
// difference +0xb), so the spill is not one count. Forms: the state pointer as one conditional expression in each arm
// 576 (2359 B); one state pointer chosen ahead of the branch for both arms 508 (2305 B); the unit's parent index read
// at each use instead of its local 557 (2334 B); one fallback block after the branch behind a computed flag 584 (2228
// B); the inactive listener handled first with `continue` 448 (2292 B, frame 0xe8, but the inactive stores then come
// first where retail places them after the active code: the arms swapped, not kept). Body unchanged.
// M3 lane 3 r342 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 472, 259 rows unmatched when the
// listings are aligned, 66 with registers and offsets masked). Forms: the listener record's four copies in retail's load
// order (the two axes and the velocity rows ahead of the position) 472; the entry test as one guarded block 472; the five
// per-listener outputs declared at the top of the loop body 472, or at function scope 472 (the same code each); the
// blend factor passed to 0x11d950 as the field read instead of its one-use local 449 at 2314 B (frame slots repacked:
// aligned 295, masked 102, so not a gain). A forced-ranking search over live-range cuts and priorities found nothing
// below 472. Body unchanged.
// M3 lane 8 r269 (H2M_FAST with 0x220790 and 0x125b40, MATCH each run; control 472, aligned rows 266, 132 with registers
// masked). The recorded leads do not add up: the inactive listener first with `continue` 448 (2292 B, frame 0xe8, the
// result still spilled with NONE in EBX; arms swapped); that with the rotate helper's quaternion locals declared w, j, k,
// i 448 (same code); that with the blend factor passed as the field read 588 (2351 B); all three 575 (2340 B); the
// declaration order and the field read without the `continue` 477 (2309 B). Body unchanged.
// M3 lane 14 r195 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 472, aligned rows 333, 188 with
// registers masked). Forms: the rotate helper's dot terms written i, k, j 472 (same code: the sum is reordered by the
// compiler); the left axis crossing the forward row just stored in the listener (`&local_23->forward`) 522 (2287 B);
// LEAD: the velocity scaled in a named copy (`vector3f local_28 = local_10;`, the scale and the three rows on the copy)
// 469 at 2335 B (aligned 211, masked 134): the NONE constant loses its register (its weighted cost drops to zero), so
// the 0x155760 result takes EBX as in retail, the player arm compares with immediates and the scale test is kept, but
// the copy is a 12-byte stack home (frame 0xf4) moved with integer loads and the loop head's `or esi, -1` is gone; a
// 3-point gain, not kept. On that lead: the zone result stored straight 475; the copy made ahead of the transform
// stores 475; the copy written as an if/else (scaled members or a plain copy) 536; member-wise braces 490; the scale
// through the existing vector3f_scale 481. Body unchanged.
// M3 lane 6 r286 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 472, 333 rows unmatched when the
// listings are aligned; body unchanged). Ledger (own words): the NONE constant is one candidate of priority 26 over the
// whole player arm, and only four of its eight uses count: the 16-bit compare of the state global in each arm and the
// two fallback stores (a register compare with NONE counts 0); the 0x155760 result totals -6. A forced-ranking
// diagnostic that ranks the result above the constant gives 478 at retail's 2290 B and frame 0xe8: the result takes
// EBX and the player arm compares with immediates, but the constant is then loaded in the fallback block alone
// (`or eax, -1` ahead of the two stores) and the loop head compares with an immediate, where retail loads it into ESI
// at the loop head for the head compare and the fallback stores only. So retail's constant spans the loop head and the
// fallback block and nothing of the player arm; no form here gives that. Forms: the rotate helper's dot through the
// existing dot3f on the quaternion's vector part, either argument order, 475 at 2300 B (aligned 414: the sum comes out
// i, j, k; retail sums j, k, i and this body i, k, j); the dot spelled i, j, k or vector-first 472 (same code); the
// vector's three components named in the helper, or the dot on the quaternion's fields with the locals kept elsewhere,
// 1018 and 1014 (1757 and 1761 B: the helper is then called, not expanded). With the helper marked __forceinline (a
// diagnostic only; alone it is the same code, 472): the named vector components 566 (2374 B), the dot on the
// quaternion's fields in j, k, i order 491 (2323 B, aligned 303). The player index fetched ahead of the in-use test
// 556 (2322 B); the unit and parent indices as unsigned long 472 (same code); the leaf and cluster through loop-top
// NONE locals stored once after the branch, re-measured on the kept left-axis form, 539 (2321 B: two NONE registers,
// the head compares with an immediate, the result still spilled). Diagnostic (reverted): the player arm's two 16-bit
// NONE compares spelled as unsigned 0xffff compares 512 (2328 B): with those two counted uses gone the constant loses
// its register at the loop head as well, the result is still spilled and EBX goes to the state address. Also seen:
// retail's zone test keeps the masked zone index in EBX and copies it (`mov esi, ebx`) before scaling; this body
// scales it in place.
// The typed unit seat block scores 472. Selecting the parent by camera scores 521, the eligible seat 764,
// the first camera decision as a Boolean 572, the parent by camera and seat 726. Both parent selections
// recover the 0xe8 frame. A shared fallback selected by seat or parent scores 705 or 700 with a 0x124
// frame. Carrying the admitted unit through the position and velocity queries scores 514.
// M3 lane 7 r271 (reduced-image screens with 0x220790 and 0x125b40, MATCH each run; control 472 at 2308 B, 333 rows
// unmatched when the listings are aligned; body unchanged). Ledger (own words): the NONE constant is a late candidate
// with eight uses over the loop head, the player arm's tests and the two inactive-arm stores (priority 26) and the
// only one EBX is free for, so the 0x155760 result (first-pass total -6) stays in memory; retail's -1 register (ESI)
// covers the loop head and the inactive arm only. Forms: the inactive arm first as a negated if/else 448 (2292 B, the
// same code as the listed `continue` form: NONE still in EBX through the player arm, the result still spilled, the
// inactive stores laid out first; an arm swap, not kept); the player index fetched ahead and tested directly in place
// of the in-use call 543 (2310 B, the head loses retail's `setne`); the velocity scaled `inverse * component` 472
// (same code); the three velocity rows written k, j, i as 0x1427f0 writes them 472 (same code), with the scale order
// too 472; the three rows through the existing dot3f 492 (2324 B, aligned 283). BLOCKED-BY 0x1420f0 and 0x1427f0
// (retail expands both here; their file is built /Ob1 and was another lane's this round, so the `inline` form could
// not be re-measured) and BLOCKED-BY 0x16f3a0 as before.
// M3 lane 7 r272 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 472 at 2308 B, aligned 333). Kept:
// the player index and the zone result read in place instead of through one-use locals, 466 (2314 B, aligned 286;
// each alone 470, aligned 292). Forms on main's body: the 0x155760 result as `word` 472 and tested as a bare value 472
// (same code); the seat index named for its test and its scale 484 (2321 B). On the kept form: the unit record pointer
// folded into the definition lookup 473 (2302 B, aligned 386); the seat's scale read at the call instead of its local
// 430 (2295 B, aligned 376: positional only, further from retail; not kept); both 463 (2291 B, aligned 410); the unit
// definition pointer folded into the seat address 473 (2302 B, aligned 386). Retail keeps NONE in ESI over the loop
// head's in-use test and the inactive arm's two stores only, and the 0x155760 result in EBX; this body still holds
// NONE in EBX across the player arm's compares and spills the result. BLOCKED-BY 0x1420f0 and 0x1427f0 (their file was
// another lane's again this round) and 0x16f3a0 as before.
// M3 lane 3 r355 (fast screens with 0x220790 and 0x125b40, MATCH each run, and every matched caller of 0x1420f0 and
// 0x1427f0; control 466, aligned 286, register-masked 121). The listener frame through the existing 0x1420f0 and
// the velocity rows through the existing 0x1427f0, with `inline` on both definitions (their file is built /Ob1)
// 468 at 2297 B (aligned 358), and six matched callers of 0x1420f0 lose their match (0x107ed0, 0xee090, 0xaaca0,
// 0xba160, 0xb92d0, 0x112e20: the keyword expands it even past their noinline declarations); only 0x1420f0 so 469
// (2285 B, the same six lost); both as plain calls 886 (1921 B). The rotate helper in the vector-rotate spelling of
// src/unknown_141590.cpp's file-local helper (w squared named, the doubled w after the dot) 473 (2306 B), the same with
// the four quaternion locals kept 1014 (1761 B: the helper is then called). Body unchanged.
// M3 lane 16 r237 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 466, aligned 286, register-masked
// 121). The listener record's four copies written forward, left, position, up 466: the copies then come in retail's
// order, but every frame offset there is still 4 off (the spilled 0x155760 result), so only the order changes; the
// record built from one brace initialiser 466 (same code); the velocity rows in 0x1427f0's scalar form, re-measured on
// this body, 466 (2303 B, aligned 243, masked 91: no positional gain); that with the left axis written k, j, i in
// cross3f's terms 498 (2319 B); the scalar form with the brace initialiser 466 (same as the scalar form). Body
// unchanged.
// M3 lane GD r13 (32 fast trials + plain check across all 76 file functions, 0x18c060, 9 callees and 0x185be0/0x1c4590,
// all 87 peers MATCH; baseline 466 at 2314/2290 B, frame 0xec, al=286, mk=121). Kept 466 -> 336 (-130, plain 336 at
// +0x12, 2297/2290 B, exact frame 0xe8, 538/538 insns, al=314, mk=112): dropped the four rotation_i/j/k/w copy locals
// in function_1275d8 so it reads arg_0->i/j/k/w directly (snapping the frame to 0xe8 and all 90+ tail offsets to retail,
// tail mk=0). Other forms: direct arg_0 with w*w*2/dot*2/w*2, cx/cy/cz locals, dot i/j/k, add-term swap, retail mul
// operand order, cross3f_staged, local_21 declared before local_13, forward/up/position/location/velocity renames or
// 8/7 swap all 336 (identical code); param order (v,q,out) 352 (0xec), (out,q,v) 463 (0xec); square local 473 (0xec);
// dot3f in rotate 531 (0xf0), in velocity 485 (0xec); w2 before dot 526 (0xec); only w local 481 (0xec, al=249);
// real_point3d_set on 336 428 (0xe8, al=288, mk=106); scalar velocity on 336 447 (0xec, al=233, mk=100), on 466 466
// (al=243, mk=91); velocity copy on 336 565 (0xf4, al=228, mk=95); long local_4 with (short) test on 336 466 (0xec);
// inline 0x16f3a0 helper 485, inline object_get 466, local inline 0x1420f0+0x1427f0 461 (al=235, mk=110); local_32
// fields c/18/24/0 on 336 333 (statement order, not kept).
// M3 lane 14 r204 (fast screens with 0x125b40, 0x220790 and 0x1c4590 MATCH, 0x185be0 2 in the reduced image as on main;
// control 336 at 2297/2290 B). Reading: retail holds NONE in ESI only on the path where the local player is not in use
// (its compare and the two NONE stores) and gives EBX to the seat-test short, where ours keeps NONE in EBX through the
// whole loop body and spills that short. Forms: local_19 used for the three interpolation products 493 (2314 B); the seat
// factor read at the 0x11d950 call with local_19 dropped 475; the seat index named once for its test and the seat address 488
// (2331 B); the anchor point read through local_6 at each use 506 (2318 B); the five output declarations ahead of the
// player lookup 336 (same score). Body unchanged.
// M3 lane GD r16 (21 compiled fast trials with 0x220790 and 0x125b40 MATCH each run; control 336 at 2297/2290 B,
// fr 0xe8, 538/538 insns, al 317, mk 116; body unchanged): on this 336 base, `real_point3d_set` + scalar 0x1427f0
// velocity rows together 454 (`0xec`, `543/538`, `al 232, mk 98`; with vector renames 454 same code; with full 0x1420f0
// left-axis 515 at `0xe8`, `al 359, mk 149`); in `function_1275d8`, two-step `arg_2->i = (cross) * local_2 + q->i *
// local_1; arg_2->i += local_0 * arg_1->i;` (or via `ri/rj/rk` or `q*local_1` first) 486 (`0xec`, `543/538`, **`al 217,
// mk 71`**: fixes the rotate block's add order, double `2*w` spills and the entire 55-insn second rotate verbatim, but
// keeps `local_4` spilled at `+0x7c` so frame grows to `0xec`; lead for once `local_4` takes EBX; combined with
// `real_point3d_set`+scalar velocity 454, `al 221, mk 97`); three-step `+=` per component (directly, via `ri/rj/rk`,
// `__forceinline`, `w*w*2` or single `t`) 468 (`0xec`, `539/538`, `al 248, mk 78..80`, with `real_point3d_set`+scalar
// 454); `cross3f(&arg_0->vector, arg_1, &cross)` 519 (`0xfc`); `cross3f` + `vector3f_add_scaled` 519 (`0xf8`); 3-pass
// `vector3f_add_scaled` without `cross` 562 (`0xe4`); `arg_1` scalar copies 580 (`0xf8`); `2*w` before dot 526 (`0xec`);
// `cam_forward` local pointer for `&local_6->field_20` 467 (`0xec`, with 3-step `+=` 465); bare `local_4` truth test 336
// (same code). Still BLOCKED-BY `local_4` spill / 0x1420f0 / 0x1427f0 / 0x16f3a0.
// M3 lane 1 r218 (fast screens with 0x220790 and 0x125b40, MATCH each run; control 336, aligned 314, register-masked
// 112). Allocator reading: NONE is one constant candidate (priority 26, eight references from the loop head through the
// else arm, the player arm's compares included) and takes EBX; the 0x155760 result ranks -6 (+36 from its two blocks,
// -42 for the five blocks it spans unread) and is spilled. Re-measured: the velocity rows in 0x1427f0's scalar form 447
// (0xec frame): forward, up and position then sit at retail's low homes and the rest four bytes high, since retail's
// frame has no cell for that result (EBX). Forms: the state pointer chosen by a ternary in both arms 555 (2339 B); that
// selection made once above the vehicle test 543 (2274 B: retail tests g_4686c4 in each arm); the else arm's two NONE
// stores swapped 336 (masked 114); the in-use test negated with its arms swapped 448 (the stores are then laid out
// first and NONE still holds EBX over the player arm), with the scalar velocity rows 522. Body unchanged.
// M3 lane GD r20 (38 compiled fast trials across 3 batches with 0x125b40, 0x185be0, 0x1c4590 and 0x220790 MATCH each
// run; control 336 at 2297/2290 B, fr 0xe8, 538/538 insns, al 334, mk 112; body unchanged). On this 336 base: local_6
// before local_13 533 (fr 0xe8, +two-step rotate 557 fr 0xec mk 75, +scalar vel 531); ternary local_6 in if-arm only
// 556 (+two-step 577); explicit if/else for local_6 in both arms 555 (fr 0xe4, local_4 takes EBX `test bx, bx`!), in
// else-arm only 542 (fr 0xe4, `test bx, bx`); local_14 read inline 536 (+two-step 552); inverted inner local_3/local_14
// checks 336/336 (same code); nested local_4 check 591; typed 12-byte object header indexing 336; function_1275d8
// returning vector3f * 336; loop-top word local_4 336; velocity copy + two-step rotate 585 (fr 0xf4, `test bx, bx`,
// al 217, mk 70); inline scalar velocity (retail row order) 447 (fr 0xec, +two-step 452, +real_point3d_set 454; via
// local_1->velocity_scale or const view 446..453 fr 0xec). Match-pursuit with local inline 0x1427f0/0x1420f0/zone
// helpers (reverted, 1-caller helpers): inline 0x1427f0 helper alone 384 (2286 B, fr 0xe8, 537/538, al 244, mk 108:
// exact forward/up/position slots and verbatim 85-insn tail off by 1 slot; +real_point3d_set 384 mk 103); + two-step
// rotate 380 (2300 B, fr 0xec, 538/538, al 216, mk 52; +if/else local_6 in both/if/else arms 543/541/533, else-only
// gives fr 0xe8 `test bx, bx` al 191 mk 54; +inline 0x1420f0 helper 434 mk 49; renamed forward/up 380); zone helper
// reading `cluster->zone` once into local + `z_idx` gives `test bx, bx` (result moves to dl, freeing EBX from NONE):
// alone 538 (fr 0xe4), +two-step 556 (fr 0xe8, al 205, mk 67), +inline 0x1427f0+two-step 517 (2295 B, fr 0xe8, 535/538,
// al 186, mk 52), +inline 0x1420f0(cross3f)+0x1427f0+two-step 518 (2297 B, fr 0xe8, 536/538, al 173, mk 44: prologue,
// player/seat/interp, entire 55-insn 2nd rotate, fallbacks and 85-insn tail all match; residual is `or eax, -1` in
// else-arm instead of `or esi, -1` at loop head, shifting positional score).
// M3 lane GB r83 (13 compiled fast trials with 0x125b40, 0x220790, 0x14ddc0, 0x14de70, 0x155760 and 0x16f3a0 MATCH each
// run; control 336 at 2297/2290 B, fr 0xe8, +0x12; body unchanged): existing `quaternion_rotate_point` 473 (2306 B, fr
// 0xec); `function_1275d8` in `unknown_141590.cpp` or `unknown_11cb00.cpp` form 473/473 (2306 B, fr 0xec); `short` loop
// counter 576 (2328 B, fr 0xec); `!function_14ddc0` early `continue` 448 (2292 B); direct `SOUND_SYSTEM->listeners[i]`
// without `local_1` 457 (2286 B); named `player_index` 466 (2314 B, fr 0xec); swapped `local_3 == NONE || ...` arms 336;
// `vector3d_from_points3d` + `vector3f_add_scaled` interpolation 492 (2296 B, fr 0xec); `0x1420f0` left-axis formula 488
// (2311 B); `local_11.cluster_index < 0` 428 (2313 B); `local_1->active = true` after zone test 340; calling `0x16f3a0`
// directly 537 (2290 B, fr 0xe4, stays a call). Still BLOCKED-BY `local_4` spill / 0x1420f0 / 0x1427f0 / 0x16f3a0.
// M3 lane 2 r206 (H2M_FAST with 0x125b40 and 0x220790, MATCH each run; control 336, aligned 314, masked 112).
// Allocator reading: the NONE constant is one candidate (26: its register pays only at the two global compares and the
// else arm's two stores) and takes EBX; the 0x155760 result is -6 (+28 at its definition, +8 at its test, -22 for the
// block it spans with eleven values referenced) and is spilled. A forced-ranking search over 40 float and 40 integer
// decisions found no single one that lowers the count. Forms: lane 14 r195's velocity scaled in a named vector copy
// 565 (2348 B, frame 0xf4: the result takes EBX and the compares go to immediates as retail, but the copy's home grows
// the frame); the velocity rows in the inverse-transform scalar form 447 (2300 B); the seat's blend factor read through
// `local_19` at all four uses 493, from the seat at all four 475; one player-state pointer declared above the vehicle
// test and set in each arm 472 (2283 B). Body unchanged.
// M3 lane GC r23 (14 untried fast trials with 0x125b40, 0x220790, 0x11c120 and 0x178c80; control 336 at 2297/2290 B,
// fr 0xe8, +0x12; body and location_zones.h restored): `local_32` stores in retail's `field_c, field_18, field_0,
// field_24` order 327 (`2297 B`, fr 0xe8, all peers MATCH; NOT kept: order); scoped scalar velocity (`0x1427f0` or
// retail row order) 452/452 (`2304 B`, fr 0xec); `function_1275d8` with `(w*w)*2` and `v`-first cross terms 473 (`2306
// B`, fr 0xec), with 2-step `+=` 535 (`2347 B`, fr 0xec); cached `SOUND_SYSTEM` pointer 490 (`2330 B`, fr 0xec);
// `0x1420f0` left-axis block alone 488 (`2311 B`, fr 0xe8); `local_0 != NONE && g_4686c4 != NONE` guard on `local_6`
// 336 (same code); named `in_zone` bool 465 (`2314 B`, fr 0xec). Shared `location_zones.h` trials (restored): local
// `signed char zone` (`518`, fr 0xe4, `test bx, bx`), `+ z_idx` (`518`), `byte zone` + `z_idx` (`518`), and combined
// with scoped velocity + 2-step rotate (`498`/`523`) all break matched `0x11c120` and `0x178c80`. Still BLOCKED-BY
// `local_4` spill / 0x1420f0 / 0x1427f0 / 0x16f3a0. Body unchanged.
// M3 lane 8 r289 (fast screens with 0x125b40, 0x220790, 0x185be0 and 0x1c4590, MATCH each run; control 336). Aimed at the
// NONE constant against the 0x155760 result: the result held in a `long` 529 (2309 B), as a `word` 336 (same code); the
// else arm's two NONE stores chained 336, cluster first 336 (same code each); the player-state pointer as a ternary in
// both arms 555 (2339 B). Body unchanged.
// M3 lane GD r30 (14 untried fast trials with 0x125b40, 0x220790, 0x18c060, 0x14ddc0, 0x14de70, 0x155760, 0x11d6a0 and
// 0x11d950 MATCH every run; control 336 at 2297/2290 B, fr 0xe8, +0x12, al 217, mk 153; body unchanged): four remaining
// add-term permutations in `function_1275d8`, `quaternionf` `vector`/`scalar` union members, base-first interpolation,
// loop-top `short local_4 = 0`, loop-top `long local_3 = NONE`, unsigned `1UL <<` camera mask, and matrix-first
// `velocity.i` all 336 (identical code); existing `vector3f_scale` (`normalize3d.h`) 477 (2299 B, fr 0xe8); env loop
// output pointer + pre-increment 487 (2331 B, fr 0xec, al 152, mk 133); direct `local_6->field_0` interpolation 506
// (2318 B, fr 0xec); named `bool use_vehicle` 713 (2492 B). Still BLOCKED-BY `local_4` spill / 0x1420f0 / 0x1427f0 /
// 0x16f3a0.
// M3 lane GC r28 (14 untried compiled fast trials with 0x125b40, 0x220790, 0x18c060, 0x14ddc0, 0x14de70, 0x155760,
// 0x11d6a0 and 0x11d950 MATCH each run; control 336 at 2297/2290 B, fr 0xe8, +0x12, al 217, mk 153; body unchanged):
// `s_sound_listener` transform union, `local_1` scoped inside `if` (else indexing `SOUND_SYSTEM->listeners[local_0]`),
// separate `dot` local in `function_1275d8`, `local_23->scale = 1.0f` after `forward`, `local_32` before `local_29`,
// typed player/unit structs, and typed seat struct all 336 (same code; separate `dot` al 218 mk 155); direct `local_1`
// without `local_23` 476 (`2300 B`, fr 0xe8); explicit `if/else` for `local_6` in `if`-arm only 556 (`2350 B`, fr 0xe8),
// ahead of `local_13` 445 (`2321 B`, fr 0xe8); `(short)function_155760(local_0)` in shift 473 (`2306 B`, fr 0xec);
// `(local_0 != NONE && g_4686c4 != NONE)` ternary in both arms 555 (`2339 B`, fr 0xe4, `test bx, bx` but `sete/dec/and`);
// alias guard in `function_1275d8` 1018 (`1757 B`, out of line); `(w*w)*2` + `dot*2` + `w*2` + two-step `+=` 535 (`2347 B`,
// fr 0xec). Still BLOCKED-BY `local_4` spill / 0x1420f0 / 0x1427f0 / 0x16f3a0.
// M3 lane 12 r241 (fast screens with 0x125b40, 0x220790, 0x18c060, 0x14ddc0, 0x14de70, 0x155760, 0x11d6a0, 0x11d950,
// 0x11c120 and 0x178c80, all MATCH each run; control 336 at 2297/2290 B, +0x12, 142 of 538 rows different once the
// listings are aligned with stack offsets masked; body unchanged). Six forms on the 336 body, all aimed at the register
// of the 0x155760 result. r271's diagnostic re-measured on this body: both state-global tests as unsigned 16-bit 0xffff
// compares 534 (2302 B), only the player arm's 550, only the other arm's 550 (2316 B each); each time the NONE constant
// loses its register at the loop head too, EBX goes to the state address (loaded once ahead of the loop and read by
// the conditional moves) and the result is still spilled. The result's zero test first in the vehicle condition 526
// (2300 B: the same, the state address in EBX and NONE as immediates). The shift taken on the first call's result with
// no second call (a diagnostic, retail calls twice) 564 (2326 B: the state address in EDI, the head's zero register in
// ECX), and with the zero test first as well 566 (2328 B). So behind the constant the state address also outranks the
// result, and neither a nearer test nor a second use gives the result EBX. Still BLOCKED-BY the result's spill,
// 0x1420f0, 0x1427f0 and 0x16f3a0.
// M3 lane 16 r249 (fast screens with 0x125b40, 0x220790, 0x129aa0, 0x210770, 0x1427f0, 0x1420f0, 0x11c120, 0x16f3a0,
// 0x178c80, 0x185be0 and 0x1c4590; control 336 at 2297/2290 B, 314 rows different once the listings are aligned, 112
// with registers and stack offsets masked; body unchanged). The frame rows and the velocity rows here are the bodies
// of the existing 0x1420f0 and 0x1427f0, which retail expands. `inline` on 0x1427f0's definition and a call for the
// velocity rows: 384 at 2286 B (aligned 223, masked 108), but the matched caller 0x210770 then expands it too (48,
// 222 against 218 B). That + `inline` 0x1420f0 called for the frame rows: 464 at 2283 B (aligned 314, masked 192;
// its two-step cross moves the induction base, the cross3f call here is closer). On the first form, one to seven
// unused initialised locals at the top (a diagnostic of the symbol numbers behind the `[esi]` multiply sides):
// 446, 441, 451, 469, 469, 451, 450 (masked 83, 121, 99, 148, 148, 110, 81; lengths 2272 to 2303 B), no cell
// fixes both rotations. New cause for the 0x155760 result's spill, read off the allocator's priority ledger: its
// definition block gives +28 and its zero test +8, and the five blocks it crosses unreferenced take 6, 22, 4, 4
// and 6, total -6, so it is never a register candidate and the NONE constant (26) takes EBX. Seven points are
// missing. The state pointer as a ternary in both arms removes the assignment block (total +2, the result in EBX,
// retail's `test bx, bx`) but compiles the select as sete/dec/and (555, r289). One state pointer declared NULL
// ahead of the object test with the conditional assignment in each arm: 528 at 2287 B (the definition block
// counts two more candidates, +6, but the NULL then holds EDI from that block, the counter moves to EBX and the
// result is spilled again); the same with the declaration ahead of the object index: 528 (same code). Declared
// there without a value and set to NULL in each arm: -6 again. Still BLOCKED-BY the result's spill (a select
// that keeps retail's conditional move while leaving no block of its own), 0x1420f0, 0x1427f0 and 0x16f3a0.
// M3 lane GC r39 (16 compiled untried fast trials; all 9 matched peers 0x125b40/0x220790/0x11c120/0x178c80/0x16f3a0/
// 0x14ddc0/0x14de70/0x11d6a0/0x11d950 MATCH every run; control 336 at 2297/2290 B, +0x12, fr 0xe8, 538/538 insns,
// al 209, mk 105; body unchanged). Aimed at lane 16 r249's `local_6` select and `local_4` spill: reversed ternary
// `g_4686c4 == NONE ? NULL : &g_4e9bd4[local_0].state` in both arms 555 (2339 B, fr 0xe4, `test bx, bx`, still
// `sete/dec/and`, 0 cmov), in `if`-arm only 556 (fr 0xe8, spilled), in `else`-arm only 542 (2313 B, fr 0xe4, `test bx,
// bx`, `if`-arm keeps `cmovne`, al 190, mk 106; forward ternary in `else`-arm only same 542); pointer-first
// `local_6 = &g_4e9bd4[local_0].state; if (g_4686c4 == NONE) local_6 = NULL;` in both/if/else arms 546/555/542
// (fr 0xe8, spilled, cmov 0/1/1; + two-step rotate 532, fr 0xec, al 148, mk 87). Clean lead (no new helpers):
// `else`-arm explicit `if/else` (or reversed ternary) + two-step `+=` `function_1275d8` 563 (2330 B, exact fr 0xe8,
// `test bx, bx`, `if`-arm `cmovne`, al 209 -> 115, mk 105 -> 69; both arms explicit `if/else` + two-step 575, al 217):
// freeing `[esp+0x80]` from `local_4` lets two-step `function_1275d8` fit in retail's 0xe8 frame, snaps `local_7`/
// `local_8` to retail's `+0x10`/`+0x1c`, and matches 240+ consecutive insns through the player arm and both rotations;
// positional score rises only because `else`-arm `sete/dec/and` (+4 insns), the inline scale test (+4) and inactive
// `or eax, -1` (+1) shift the 85-insn tail. Other untried trials: inner vehicle/fallback arm swap 336, `local_10` after
// `local_11` 336, base-first lerp 336 (same code each); `cross3f` after `up` 341; `local_6` between `local_13` and
// `local_14` 532 (2300 B, fr 0xe8). Still BLOCKED-BY `local_4` spill / 0x16f3a0 / 0x1420f0 / 0x1427f0.
// M3 lane 16 r251 (fast screens with 0x125b40, 0x220790, 0x129aa0, 0x210770, 0x1427f0, 0x1420f0, 0x11c120, 0x16f3a0,
// 0x178c80, 0x14ddc0, 0x14de70, 0x155760, 0x11d6a0, 0x11d950, 0x185be0, 0x1c4590 and 0x16f3a0's callers 0x1396c7,
// 0x153d10, 0x176210, 0x1132f0 and 0x23de50 (45 as on main); control 336 at 2297/2290 B, aligned 314, masked 112;
// body unchanged). Aimed at the state-pointer select, which is the existing getter 0x16f3a0 written out in each arm.
// The getter called in both arms with its out-of-line marker dropped at its definition: 485 at 2329 B (frame 0xec,
// aligned 254, masked 95): it expands to retail's `xor edi, edi; cmp word; cmovne` with the index test folded away,
// the 0x155760 result is still spilled and NONE still holds EBX, and of its five other callers only 0x176210
// expands it too (371; 0x1396c7, 0x153d10 and 0x1132f0 stay calls and match). The getter in the first arm only 487
// (2331 B), in the second arm only 427 (2314 B). With the marker kept 537 at 2290 B (two calls). Other bodies of the
// getter (diagnostics on 0x16f3a0, restored): a ternary return and an early return each give 555 at 2339 B here
// (r289's sete/dec/and select, `test bx, bx`) and break the getter itself (10) and its callers (0x1132f0 65,
// 0x1396c7 1, 0x153d10 1, 0x176210 342); nested tests give the getter's own code and 485 here again. So the
// getter's body on main is the source form, its expansion is the same select as this body's, and the result's
// spill does not come from how the select is written. Still BLOCKED-BY the result's spill, 0x16f3a0 (expanded
// here and called from 0x176210 in retail), 0x1420f0 and 0x1427f0.
// M3 lane GA r111 (14 compiled untried fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH every run, 0 caveats; control 336 at 2297/2290 B, +0x12,
// fr 0xe8; body unchanged): commuted scale multiply `local_27 * local_10.*`, `velocity.j` (`j+k+i`) add order,
// `local_19` declared after lerp, commuted lerp multiply, single-exit outer `if (g_4e6948 && g_4e6948->flag1120)`,
// `local_20`/`local_21` declared at top of vehicle block, `dword` environment loop counter, and reference-parameter
// `function_1275d8` all tie 336 (identical code); `*(word *)(local_13 + 0x1fc) != 0xffff` 338 (2299 B);
// `memset(&local_23->position, 0, ...)` 419 (2284 B); `(word)local_11.cluster_index == 0xffff` 428 (2313 B);
// `if/else` reverb lookup in environment loop 436 (2321 B); direct `SOUND_SYSTEM->environments[local_30]` without
// `local_31` 477 (2300 B); `dword` outer listener loop counter 527 (2296 B, +0xb). Still BLOCKED-BY `local_4` spill,
// 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane GA r113 (33 compiled untried fast trials across 2 batches with all 9 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH every run, 0 caveats; control 336 at
// 2297/2290 B, +0x12, fr 0xe8, 538/538 insns, al 368, mk 153; body unchanged): `s_sound_listener &local_1`, `while`
// outer loop, `local_1 *= 2.0f` in `function_1275d8`, all-`i+j+k` velocity rows, and `memcpy` occlusion in env loop
// all tie 336 (identical code); `cluster_index` before `leaf_index` in active arm 337, seat before parent in vehicle
// guard 337, flipped env ternary 346, `local_32` tail fields before vectors 362, env `fade` before occlusion 367,
// `1.0f != local_23->scale` 410 (2293 B), `local_1->velocity_scale` scale check 422 (2312 B), `local_23->position =
// *g_468788` 426 (2274 B), late per-arm `local_1` 470 (fr 0xec), three `/=` scale divides 485, unrolled env loop 497
// (fr 0xec), `local_1/local_2/local_0` order in `function_1275d8` 519 (fr 0xec), hoisted `local_1->active = true` 535
// (fr 0xec), `point3f local_26` lerp copy 569 (fr 0xf4), `quaternionf` by value 942 (1833 B, out of line). Mechanism
// finding: replacing exactly one of the three `local_11 = local_6->field_c` struct copies with field-wise `leaf_index`
// + `cluster_index` stores (vehicle `cluster_index == NONE` guard 569 at 2334 B, cluster-first 569, first fallback
// 600, or second fallback 558) puts `local_11.cluster_index` in `si`, drops `NONE` off `EBX`, puts `local_4` in `EBX`
// (`test bx, bx`), keeps both `cmovne`s, and shrinks the frame to `0xe4` without touching `location_zones.h` (doing
// two or all three gives 483/432 and returns `NONE` to `EBX`, + two-step `+=` 513/473); combining vehicle field-wise
// `local_11` with two-step `+=` `function_1275d8` hits exact `fr 0xe8` with `test bx, bx` and both `cmovne`s at 575
// (2351 B, al 304, mk 104; three-step 575 mk 120; + scalar velocity 554; + `real_point3d_set` 554 mk 104; + both
// 547), yet loop-head `or esi, -1` still collapses to `or eax, -1` in the inactive arm. Still BLOCKED-BY `local_4` /
// loop-head `NONE` live-range split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane 4 r321 (fast with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and
// 0x11d950, all MATCH each run; control 336 at 2297/2290 B). The three velocity rows through the existing basis dot
// helper (its header included) 485; the position zeroed by one chained assignment 338; the object's parent index read
// inline at its two uses 536 (already listed above); the environment tail behind an early `if (!arg_0) return;` 336
// (same code); the object index as `unsigned long` 336 (same code); the state-pointer select moved into each inner arm
// (vehicle and fallback) 583 (2374 B). Body unchanged; still BLOCKED-BY the `local_4` spill / loop-head NONE split,
// 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane 5 r309 (H2M_FAST with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and
// 0x11d950, all MATCH each run; control 336 at 2297/2290 B, +0x12, aligned 314, masked 112). Reading: retail loads NONE
// into ESI at the loop head for the expanded in-use test and the inactive arm's two stores only, takes ESI for the
// object index and compares with immediates in the player arm; ours holds NONE in EBX over the whole loop and spills
// the 0x155760 result. Forms: the rotate helper building its result in a local vector and copying it out 1018 (1757
// B: the helper is then called, not expanded); the helper reading its input through a local copy 1018 (the same);
// the seat index named once for the test and the seat pointer 488 (2331 B, first +0x7); the parent's object pointer
// read in place with its one-use local dropped 472 (2283 B); the lerp base through a const reference to the state's
// point 503 (2273 B). Body unchanged; still BLOCKED-BY the result's spill / loop-head NONE split, 0x16f3a0, 0x1420f0
// and 0x1427f0.
// M3 lane GC r56 (20 untried compiled fast trials across 2 batches with 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH every run, 0 caveats; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, 538/538 insns, al=209, mk=105; body unchanged): `local_4` after vector decls, `local_4 > 0`, typed player
// array indexing, outer-scoped `local_20`/`local_21`, `__forceinline function_1275d8`, and `memcpy` at all three
// `local_11` copies all tie 336 (identical code); `local_4 == 1` 427 (2314 B); `goto` inner fallback 523;
// `vector3d_from_points3d` + `point_offset_along_vector` 492 (`fr=0xec`); `scaled_difference3f` + `vector3f_add` 530
// (`fr=0xec`); `local_0`/`local_2`/`local_1` order in `function_1275d8` 526 (`fr=0xec`); struct store for `local_1`
// location 476 (`fr=0xe8`); inactive `s_location` struct copy 515 (`fr=0xf4, al=162`). `cross3f(&local_8,
// &local_23->forward, &local_23->left)` 522 (`2287 B, fr=0xe4`) puts `local_4` in `EBX` (`test bx, bx`) with both
// `cmovne`s intact (both `up`/`forward` from `local_23` 561 at `fr=0xe0`; with `cross3f_staged` 531, two-step `+=`
// rotate 530, scalar velocity 543, both 530, + `real_point3d_set` 485 at `2277 B, 538/538 insns, fr=0xe4`), but shifts
// the `ebp` induction base to `[edx+0x9c]` and still drops `or esi, -1` at the loop head. Still BLOCKED-BY `local_4`
// spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane 15 r212 (H2M_FAST with 0x125b40, 0x220790, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950, MATCH each run; control
// 336 at 2297/2290 B, aligned 317). Frame reading: slots over 0x80 bytes are packed by references per byte, and
// retail's order (forward, up, point, object index, state cursor, location, ..., velocity after six 4-byte slots)
// puts the velocity vector far lower than here, where its in-place rescale gives it 16 references. Forms: the
// listener's own fields instead of the transform view 476 (2300 B); the velocity rows through a pointer to the
// listener's velocity 485 (2329 B, aligned 256); the rescale on a copy of the velocity 565 (2348 B, aligned 231); the
// listener pointer declared in each arm 485 (2329 B, aligned 257); that with the listener's own fields 330 (2298 B,
// aligned 317: under the bar and a declaration moved into the arms, not kept); with the rescaled copy too 562. Body
// unchanged.
// M3 lane 7 r292 (fast screens; control 336 at 2297/2290 B; 142 rows differ once aligned with stack offsets masked,
// 68 with registers masked too): the state pointer as a ternary in both arms 555 (2339 B); local_8 declared ahead of
// local_7 336, the result as `word` 336, the inactive arm's two NONE stores in the other order 336, the result tested
// as a bare value 336 (the same code each). Allocator reading: the 0x155760 result (local_4) is never coloured here,
// its weighted cost is -6 (two referenced blocks +36 against five live, unreferenced blocks between the call and its
// test, -42, the block after the shift test alone -22); the NONE constant then takes EBX from the loop head to the
// inactive arm with 8 references. A forced-ranking search moving only the result's priority (to 11 or 17) leaves 336,
// and moving it to the top gives 524 (frame 4 bytes smaller), so more than that one decision differs. Body unchanged.
// M3 lane 7 r293 (H2M_FAST with 0x125b40 and 0x220790, MATCH each run, and 0x16f3a0's callers 0x176210, 0x153d10 and
// 0x1396c7; control 336). Aimed at the player arm's bsp-index tests (the NONE constant's counted uses there; retail
// compares them with an immediate): the state pointer through 0x16f3a0 with its `noinline` dropped, both arms 485 (2329
// B), the success arm only 487 (2331 B), each also expanding it into 0x176210 (lost); with `inline` on its declaration
// 485 (0x176210 and 0x1396c7 lost); a file-local `__forceinline` copy of its body in both arms 485, the success arm
// only 487. Expanded, its 16-bit test still compares with the NONE register (`cmp word ptr [global], bx`) and the
// result stays spilled, so retail's immediate does not come from expanding that helper. Body unchanged.
// M3 lane 16 r260 (H2M_FAST with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and
// 0x11d950, MATCH each run; control 336 at 2297/2290 B, aligned 314). Forms: the in-use test through a named `bool`
// 466 (2314 B, frame 0xec); the 0x155760 result declared ahead of the player's unit index and assigned after it 336
// (same code); the result as `short const` 336 (same code); the result kept as a `bool` (`!= 0` at the call) 566
// (2344 B); the transform view as a const pointer 336 (same code); the scale read into a named local for its test
// and divide 489 (2334 B, aligned 245, masked 116); the vehicle condition as a named `bool` re-measured 713 (2492 B,
// as listed). Body unchanged; still BLOCKED-BY the result's spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and
// 0x1427f0.
// M3 lane 1 r237 (H2M_FAST with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and
// 0x11d950, all MATCH each run; control 336 at 2297/2290 B, +0x12). Forms: the object index read under a second in-use
// test (a conditional with NONE in its other arm) 438 (2303 B, first +0x7); the four vectors and the location named
// for their roles 336, and with forward and up named so they sort the other way 336 (same code: these homes do not
// follow the names); the state pointer chosen between the vehicle record and its parent index read 532 (2300 B); the
// object index as `long const` 336 (same code); the lerp's result point declared with the vectors at the block top 336
// (same code). Body unchanged; still BLOCKED-BY the result's spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and
// 0x1427f0.
// M3 lane 1 r239 (H2M_FAST with 0x125b40 and 0x220790, MATCH each run; control 336 at 2297/2290 B, +0x12). A
// forced-ranking search over twelve single decisions found nothing under 335 (2079 left untried), so no one ranking is
// the cause. Forms: the active flag set at the top of the in-use arm 467 (2313 B, first +0x7); the rotation quaternion
// declared with the output vectors at the in-use block top 336 (same code); the parent and object index tests written
// constant first 336 (same code); the tail record declared ahead of the environment array 336 (same code); the listener
// array read into a local before the loop 485 (2329 B). Re-measured lead: the tail record filled forward, up,
// position, velocity (retail's store order) 327, a statement order, not kept. Body unchanged.
// F544 (control 336, 2297/2290 B). Select the location for the zone test and final stores by cluster 520,
// use the state location directly only in the ordinary arms 535, default to the computed location after the
// query 454 or before the player test 481. Conditional mode mask 535, accumulate the accepted bits 555.
// Select the seat by parent presence 487, with default index 485, across the state lookup 503. The last
// and the early location default recover test bx, bx and both cmovne in 0xe8 but lose the loop-head
// or esi, -1. The original still spills the first mode and carries NONE in EBX. Body unchanged.
// F558 (336). The first mode still spills at ESP+0x80 with NONE in EBX. Set NONE only in the
// inactive arm and publish both indices, just cluster or just leaf after the branch from the
// location 521/541/552, from scalar outputs 546/548/530. The first two location forms get
// test bx, bx and both cmovne at 0xe4 but load NONE in the inactive block. Use s_127401 for
// the outputs with fallback field copies 575, whole copy 732. Object with mode by assignment
// or initializer 466 each, mode with parent 467.
// Mode with unit or seat 470/487, parent with seat 475. Shared location with the two-step
// rotation 558 at 2327 B gets the 0xe8 frame and test bx, bx, still no loop-head or esi, -1.
// Select the vector3f_scale result or source 482, update the source pointer only on rescale
// 517, select its in-place result 465, fill the scaled value on both arms 449. Body unchanged.
// M3 lane GB r121 (12 untried compiled clean single-file fast trials with all 9 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336
// at 2297/2290 B, +0x12, fr=0xe8, al=325, mk=112; body unchanged): split entry guards, commuted camera mask `(3 & ...)
// != 0`, velocity-first products in all 9 velocity terms, `k, j, i` velocity rows, commuted scalar products in
// `function_1275d8`, pre-increment on both loops, and swapped outer player/fallback arms all tie 336 (identical code);
// `position` zeroed right after `scale` 344 (`2297 B`); all three lerp bases hoisted ahead of stores 347 (`2297 B`);
// `local_32.field_30`/`field_34` set before vectors 362 (`2297 B`); saving/restoring `old_active` in inactive arm 431
// (`2312 B, al=303, mk=146`); `short` environment loop counter 509 (`2187 B`, stops unrolling). Still BLOCKED-BY
// `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane 13 r231 (fast screens with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0
// and 0x11d950, MATCH each run; control 336 at 2297/2290 B, aligned 317). Forms: the listener loop's counter as `short`
// 576 (2328 B); the zone flag stored ahead of the active flag 340; the fallback arm's copies in the state's field order
// (position, location, velocity, forward, up) 451 (2304 B); the mode tested first in the vehicle test (a diagnostic of
// the mode's live range: the player arm then compares with immediates, but the mode stays in memory and the state
// pointer's constant takes EBX) 526 (2300 B, aligned 295); the five frame values declared at the top of the listener
// loop body 336 (same code). Re-measured: the environment loop's counter as `short` 509. Body unchanged; still
// BLOCKED-BY the result's spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane GD r66 (13 compiled untried fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, al=209, mk=105; body unchanged): reading velocity into three scalar locals before the scale test (0x1427f0's
// scalar pattern, either multiply order) 447 (2300 B, fr=0xec, al=134, mk=91; + real_point3d_set zeroing 454, al=131,
// mk=89, same with retail tail store order 454); two-step `+=` sum in `function_1275d8` alone 486 (2326 B, fr=0xec,
// al=100, mk=64: matches both quaternion rotations and dual 2*w spills, + scalar velocity 452, al=120); `function_1275d8`
// via `dot3f` + `cross3f` 531 (fr=0x100), via `basis_dot_xzy` 498 (al=170), via `(w * w) * 2.0f - 1.0f` 473; 0x1420f0's
// staged `left` local + scalar velocity 515 (fr=0xe8); `long local_4` 487 (fr=0xe8); `local_4` tested between parent and
// seat 530 (fr=0xe8); file-local inline copies of 0x1420f0 and 0x1427f0 384 (2288/2290 B, fr=0xe8, al=151, mk=102:
// snaps forward/up/position to +0x10/+0x1c/+0x28, drops the 3 velocity write-backs, and matches all three velocity dot
// rows; NOT kept: local copies of existing helpers). Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0,
// 0x1420f0 and 0x1427f0.
// M3 lane GC r64 (14 compiled untried fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, al=209, mk=105; body unchanged): 2-site `__forceinline` fallback state-copy helper ties 336 (identical code;
// plain `static inline` stays out of line, 589 at `2164 B`); `local_29`/`local_32` at function scope 376 (`2297 B,
// fr=0xe8`); explicit `(j+k)+i` matrix-first velocity rows 428 (`2314 B, fr=0xe8, al=190, mk=92`); two-step `+=` in
// `function_1275d8` starting with `(cross) * local_2` (direct or via three scalar locals) 431 (`2312 B, fr=0xe8, al=181`),
// starting with `local_0 * v + q * local_1` 526 (`fr=0xec`); `__forceinline` second-`0x14ddc0` unit lookup 438 (`2303 B,
// fr=0xec`), explicit `if (function_14ddc0(local_0))` for `local_3` 562 (`2316 B`); separate velocity-output vector copy
// 456 (`fr=0xf8`); 3-site `static inline` or `__forceinline` scalar lerp helper 463 (`2311 B, fr=0xec`); boolean fallback flag 466 (`2314
// B, fr=0xec, al=163, mk=90`); `long local_4 = (short)function_155760(local_0)` 529 (`2309 B`).
// M3 lane GC r67 (14 compiled untried fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, ins=538/538, al=217, mk=153; body unchanged): dropping `local_19` 475 (`2298 B`), using `local_19` in all
// three lerp lines and `function_11d950` 493 (`2314 B`), dropping `local_26_x/y/z` 506 (`2318 B, fr=0xec`), dropping
// both 405 (`2297 B, fr=0xe8, al=193`); indexing `SOUND_SYSTEM->listeners[local_0]` directly without `local_1` 457
// (`2286 B`), sharing a `sound_system` local across both loops 490 (`2330 B, fr=0xec`); forward ternary or explicit
// `if/else` for `local_6` in the `if`-arm only both 556 (`2350 B, fr=0xe8`, 1 `cmovne`); nesting `local_4 != 0` 591
// (`2420 B`), nesting the outer player `if` 645 (`2453 B, fr=0xec`); in `function_1275d8`, `(w * w) * 2.0f - 1.0f` +
// `local_2` ahead of `dot * 2.0f` + `v * local_0` 477 (`2307 B, fr=0xec`), with two-step `+=` 489 (`2324 B, fr=0xec,
// al=146`); pointer-stepped environment loop 424 (`2305 B`); combined direct lerp + rotate + `sound_system` local 466
// (`2319 B, fr=0xec`). Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane GC r69 (12 compiled untried single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, ins=538/538, al=368, mk=105; body unchanged): `word local_4 = (word)function_155760(local_0)`, right-hand
// `* 2.0f` on all three scalars in `function_1275d8`, and a 2-site file-local inline object-pointer getter all tie
// 336 (identical code); scaling `local_10` through a pointer local 486 (`2330 B, fr=0xec, al=312, mk=86`), zeroing
// `local_23->position` through a pointer local 487 (`2331 B, fr=0xec, al=313, mk=88`), and naming `reverb_index` in
// the environment loop 487 (`2331 B, fr=0xec, al=313, mk=89`) keep the `scale != 1.0f` test but leave `local_4`
// spilled; a file-local early-return unit-lookup helper 493 (`2305 B, fr=0xec`); a file-local point-lerp helper 499
// (`2310 B, fr=0xec`); pre-initializing `local_1->leaf_index`/`cluster_index` to NONE ahead of `if (function_14ddc0)`
// 523 (`2298 B, fr=0xe8`, + two-step `+=` rotate 563 at `2327 B, fr=0xec, al=281, mk=74`, still spilled); passing
// `vector3f` by value to `function_1275d8` 668 (`2448 B, fr=0x108`), returning `vector3f` by value 1000 (`1818 B`,
// stays out of line). Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane GB r135 (15 untried compiled fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120, 0x178c80,
// 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, ins=538/538; body unchanged): a file-local inline listener getter, a 2-site file-local inline tag-definition
// getter, `memcpy` at the vehicle `cluster_index == NONE` guard only, and `local_1->active = true` at the end of each of
// the three active arms all tie 336 (identical code); in `function_1275d8`, reusing `local_2 = 2.0f * arg_0->w` for
// `local_0 = local_2 * arg_0->w - 1.0f` 407 (`2283 B, fr=0xe4`) and with two-step `+=` 379 (`2316 B, fr=0xe8`), `w`
// scalar local + two-step `+=` 535 (`2347 B, fr=0xec`), separate dot local + `local_2` ahead of `dot * 2.0f` + two-step
// `+=` 489 (`2324 B, fr=0xec`); a file-local inline entry-options guard 414 (`2300 B, fr=0xec`); `local_1->velocity_scale
// = 1.0f` set ahead of `local_23` 427 (`2314 B, fr=0xe8`); outer `local_3 == NONE` and mask split with `goto` 444 (`2296
// B, fr=0xec`); a `short` cluster-index local at the vehicle guard 466 (`2314 B, fr=0xec`); a 2-site file-local inline state
// getter without the index check 485 (`2329 B, fr=0xec`); environment loop output pointer local with post-increment 487
// (`2331 B, fr=0xec`); `!=` bounds on both loops 489 (`2203 B, fr=0xe8`, stops environment unroll). Every trial kept
// `local_4` spilled and `NONE` in `EBX`. Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0
// and 0x1427f0.
// M3 lane GC r73 (14 untried compiled single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH every run; control 336 at 2297/2290 B, +0x12,
// fr=0xe8, ins=538/538, al=209, mk=105; body unchanged): retail cross-term operand order in `function_1275d8`,
// `__forceinline function_1275d8` with three scalar output locals, and declaring `local_11`/`local_10` ahead of
// `local_7`/`local_8`/`local_9` all tie 336 (identical code); `do/while` listener loop 341 (`2297 B, fr=0xe8,
// al=215, mk=136`); `forward`/`up` pointers on `local_23` with scalar velocity locals 465 (`2308 B, fr=0xec, al=151`),
// alone 483 (`2320 B, fr=0xec, al=167`); separate `dot`, `2*w`, `dot*2` in single-line `function_1275d8` 477 (`2307 B,
// fr=0xec`); `s_127401 const &` in both fallbacks 483 (`2320 B, fr=0xec, al=150`); `vector3f const *` for `local_10`
// in the velocity rows 485 (`2329 B, fr=0xec, al=136, mk=94`); `reverb_tag` local in the environment loop 487 (`2331 B,
// fr=0xec, al=151, mk=96`); `do/while` environment loop 490 (`2203 B`, stops unrolling), both `do/while` 495; `(word)`
// handle casts 539 (`2308 B, fr=0xec`); in-place `+=` lerp on `local_9` 577 (`2371 B, fr=0xe8`). Every trial kept
// `local_4` spilled and `NONE` in `EBX`. Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0
// and 0x1427f0. Body unchanged at 336.
// M3 lane GD r77 (12 untried compiled single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at
// 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=368, mk=105; body unchanged): `memcpy` for `local_23` forward/up/
// position, `memcpy` for both fallback vector/point copies, and `memcpy` for `local_32` defaults all tie 336
// (identical code); staged `+=` scalar velocity sums `vi`/`vj`/`vk` 474 (`2318 B, fr=0xec, al=342, mk=83`), separate
// `s_location` + ternary copy into `local_11` 480 (`2296 B, fr=0xec`), inline `1.0f / local_23->scale` at each axis
// 485 (`2306 B, fr=0xe8`), indexed environment output pointer `out_env` 487 (`2331 B, fr=0xec, al=313, mk=89`), `dx`/
// `dy`/`dz` lerp locals 496 (`2304 B, fr=0xe8`), separate output quaternion `local_22` for `function_11d950` 505
// (`2323 B, fr=0xfc, al=339, mk=93`), and in `function_1275d8`, staged `+=` dot 521 (`fr=0xec`), right-associated
// `(q*local_1 + local_0*v)` 526 (`fr=0xec`), and `cross3f_staged` helper 526 (`fr=0x100`). Every trial kept `local_4`
// spilled and `NONE` in `EBX`. Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and
// 0x1427f0. Body unchanged at 336.
// M3 lane GB r139 (15 untried compiled single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at
// 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=145, mk=116; body unchanged): explicit `local_10.* = local_10.* *
// local_27` and `!(local_23->scale == 1.0f)` both tie 336 (identical code); `blend_ptr` pointer local at all 4 blend
// uses 427 (`2314 B, fr=0xe8, mk=108`); `short bsp_index = g_4686c4` in both arms 465 (`2305 B, fr=0xec`) and once
// ahead of the player test 487 (`2331 B, fr=0xec`); `player` pointer local, `def_idx` local, and `real zero = 0.0f`
// for position zeroing all 466 (`2314 B, fr=0xec`); `cam_up` pointer local 468 (`2311 B, fr=0xec, al=97, mk=66`);
// `fwd`/`left`/`up` const references in velocity rows 473 (`2317 B, fr=0xec, mk=104`); `reverb` pointer local with
// `if` 480 (`2327 B, fr=0xec`); `tag_idx` flipped ternary + `listener_out` pointer 485 (`2322 B, fr=0xec`); cross
// locals `cx`/`cy`/`cz` + two-step `+=` in `function_1275d8` 486 (`2326 B, fr=0xec, al=88, mk=57`); `opts = g_4e6948`
// local and 2-use `objects = g_4e0300->data` local both 487 (`2331 B, fr=0xec`). Every trial kept `local_4` spilled
// and `NONE` in `EBX`. Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body
// unchanged at 336.
// M3 lane GD r79 (12 untried compiled single-file fast trials with all 14 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0, 0x11d950, 0x155760, 0xcaf60, 0xba1d0, 0x11bed0 and 0x18c060 MATCH
// every run; control 336 at 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=314, mk=105; body unchanged): `cross3f_staged`
// on `&local_8, &local_7`, `quaternionf`/`vector3f` `.n[]` indexing in `function_1275d8`, non-const pointers on
// `function_1275d8`, `k+j+i` velocity dot term order (alone or with `cross3f_staged`), and `(local_4 & 0xffff) != 0`
// all tie 336 (identical code); `local_4 >= 1` 336 (`al=315, mk=106`); `z,y,x` position zeroing 338 (`2297 B, fr=0xe8`);
// dropping `local_17` 472 (`2283 B, fr=0xe8, 536/538`); `(byte)` shift cast 473 (`2306 B, fr=0xec`); a 2-site file-local
// inline fallback-copy helper 589 (`2164 B, fr=0xec, 498/538`, stays out of line); loop-top stepped `local_1` pointer
// 614 (`2364 B, fr=0xf0`). Every trial kept `local_4` spilled and `NONE` in `EBX`. Still BLOCKED-BY `local_4` spill /
// loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GD r81 (14 untried compiled single-file fast trials across 2 batches with all 14 matched peers 0x125b40,
// 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0, 0x11d950, 0x155760, 0xcaf60, 0xba1d0, 0x11bed0
// and 0x18c060 MATCH every run; control 336 at 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=368, mk=105; body
// unchanged): existing `real_point3d_set` zeroing alone 428 (`2314 B, fr=0xe8, al=342, mk=103`); early `continue` on
// `!function_14ddc0(local_0)` 448 (`2292 B, fr=0xe8, 538/538`); existing `vector3f_scale` on `local_10` 477 (`2299 B,
// fr=0xe8`); existing `dot3f` velocity rows 485 (`2327 B, fr=0xec`); 2-use `short seat_index` local 488 (`2331 B,
// fr=0xec, al=314, mk=92`); existing `vector3d_from_points3d` + `point_offset_along_vector` lerp 492 (`2296 B,
// fr=0xec`); `function_1275d8` via existing `cross3f` + `vector3f_scale` + `vector3f_add_scaled` (`__forceinline`
// cross-first 494 at `2259 B, fr=0xdc`, v-first 515 at `2328 B, fr=0xec`; plain `inline` stays out of line at 1018 /
// 1014 / 1013 with velocity helpers); `local_6` ahead of `local_14` 532 (`2300 B, al=343`); dropping `local_14` 536
// (`2303 B`); ternary `local_6` in both arms 555 (`2339 B, fr=0xe4`: recovers `local_4` in `EBX` with `test bx, bx`
// and immediate `-1` compares, but replaces both `cmovne`s with `sete/dec/and` and shifts `EDI` to the state array).
// Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GD r84 (17 untried compiled single-file fast trials across 2 batches with all 9 matched peers 0x125b40,
// 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run;
// control 336 at 2297/2290 B, +0x12, fr=0xe8; body unchanged): `(byte)(1 << function_155760(local_0)) & 3` 335
// (`2294 B, fr=0xe8`, -1 under bar); `PRIVATE void function_1275d8` without `inline`, `transform4x3f &local_23`, and
// `local_0 <= 3` all tie 336 (identical code); default-then-override `if (local_31->index != NONE)` in env loop 428
// (`2319 B`); plain `static inline` second-`0x14ddc0` unit helper 438 (`2303 B, fr=0xec`); three-step `+=`
// `function_1275d8` alone 468 (`2311 B, fr=0xec`); `(byte)function_155760` shift cast 473 (`2306 B`); vehicle
// `s_127401 const &` 485 (`2329 B, fr=0xec`); flat vehicle `goto` guards 523 (`2312 B, fr=0xe8`); `cross3f(&local_23->up,
// &local_7, ...)` 536 (`2306 B, fr=0xec`); `player_index` before `function_14ddc0` 563 (`2328 B, fr=0xec`); calling
// `function_1420f0` + `function_1427f0` directly 886 (`1921 B, fr=0xe0`, out of line). Loop-top `local_11` NONE init
// with single post-`if` store 504 (`2286 B, fr=0xe4`), + two-step `+=` `function_1275d8` 543 (`2318 B, fr=0xe8`), +
// scalar velocity locals 526 (`2299 B, fr=0xe8`, + retail `local_32` order 526): recovers `test bx, bx`, both `cmovne`s,
// `or esi, -1`, and `+0x10/+0x1c/+0x28` vector homes, but emits 3 extra loop-top `local_11` init insns that shift the
// body. Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane 5 r325 (H2M_FAST with 0x125920, 0x125b40, 0x220790 and 0x11bed0, all MATCH each run; control 336 at
// 2297/2290 B). Allocator reading re-taken: the 0x155760 result scores -6 (+28 at its call block, +8 at its test,
// -42 over the five blocks between, -22 of it in the block after the shift test) and the NONE constant takes EBX
// from the loop head to the inactive arm. Forms: the result tested first in the vehicle condition 526 (2300 B); the
// object index, the vehicle object pointer and the result renamed for their roles 336 each (same code: these homes do
// not follow the names); the in-use test negated with the inactive arm first 448 (2292 B). Body unchanged; still
// BLOCKED-BY the result's spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// M3 lane GC r87 (16 untried clean single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at
// 2297/2290 B, +0x12, fr=0xe8; body unchanged): `long local_4` with `(short)local_4 != 0` and `dword local_4` with
// `(word)local_4 != 0` both 466 (`2314 B, fr=0xec, +0x7`); inverted ternary `g_4686c4 == NONE ? NULL : ...` and
// both-arm `if/else` (positive or negated) for `local_6` all 555 (`2339 B, fr=0xe4, +0x5`, dropping both `cmovne`s;
// paired with `long local_4` + `(short)` 567 at `2365 B, fr=0xe8`); unsigned `((1U << function_155760(local_0)) & 3U)
// != 0`, typed seat struct for `local_18`, commuted lerp add/mul, `local_23->scale = 1.0f` after `forward`, uniform
// `i+j+k` matrix-first velocity rows, and `i+j+k` dot order in `function_1275d8` all tie 336 (`2297 B, fr=0xe8`);
// `memset(&local_23->position, 0, ...)` 419 (`2284 B, fr=0xe8`); indexing `SOUND_SYSTEM->environments[local_30]`
// directly without `local_31` 477 (`2300 B, fr=0xe8`); storing `field_14` before `field_4` in the environment loop 367
// (`2297 B, fr=0xe8`). Still BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0.
// Body unchanged at 336.
// AC759. The first 0x155760 result still spills at ESP+0x80. game_loop_running 518, SOUND_FLAG for the camera
// mask 339, modes below two 472. Nullable player through the active test 493 or slot alone 568, nullable unit
// via object_get 580. transform_vector_into_frame_205be0 384 (forward, up and position at retail slots,
// velocity at +0x4c instead of +0x54). interpolate_real at each component 463, sharing one weight 530,
// animation_vector_interpolate 497. copy_vector for fallback vectors 467, listener axes 353, defaults 463.
// copy_point_28f8d0 for the default or all point copies 472 each. vector3f_add_scaled to finish the rotation
// with direct or vector3f_assign partial sums 486 each. Scaling in place with vector3f_assign 335 at 2296 bytes.
// NOT kept: one point, held as a patch. The projections change but the three velocity write-backs remain.
// Typed occlusion field 336. unit_action_frame_build 434, with transform_vector_into_frame_205be0 422.
// Both omit the three position clears and still spill the first mode. Body unchanged.
// M3 lane GA r153 (99 compiled untried single-file fast trials across 8 batches with all 9 matched peers 0x125b40,
// 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run;
// control 336 at 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=368, mk=153; body unchanged). On the 336 base: existing
// `local_player_exists`, existing `local_camera_get`, open-coded in-use check, `local_player_exists` + `player_index`,
// `local_camera_get` + `local_player_exists`, 2-site file-local inline object and tag getters, `k+j+i` dot order in
// single-line `function_1275d8`, and typed unit/seat views all tie 336 (identical code); direct `g_4e8c20->entries`
// read (with `local_player_exists` or `function_14ddc0`) 465 (`2311 B, fr=0xec`); cross-first two-step `+=` rotate +
// `real_point3d_set` 432 (`2314 B, fr=0xe8`); `local_player_exists` + two-step `+=` rotate 486 (`2326 B, fr=0xec,
// al=269, mk=76`); `(w*w)*2.0f - 1.0f` + `(dot)*2.0f` + `w*2.0f` two-step `+=` rotate alone 535 (`2347 B, fr=0xec`).
// Two-key mechanism finding: guarding `local_3` with a second `function_14ddc0(local_0)` ternary (`function_14ddc0` ?
// unit : NONE, using `g_4e8c20->entries` or `function_14de70`, `local_player_exists`, explicit `if/else`, typed player
// view, `local_6` before `local_14`, `long local_4` + `(short)`, `local_0 != NONE` guard, `cross3f_staged`,
// `s_sound_listener` transform union, `scale` after `forward`, `local_1` in `if` only, or `local_0 != 4` + direct env
// index) all score 438 (`2303 B, fr=0xec, ins=538/538`), splitting loop-head `NONE` out of the player arm (0 loop-top
// stores, immediate `-1` in all player-arm compares, retail stack slots for `local_7`/`local_8`/`local_13`/`local_21`),
// while the state-array induction pointer takes `ESI` across `0x155760` (`cmovne` register operand) and keeps `local_4`
// spilled; on that base: direct lerp without `local_19`/`local_26` 439 (`2308 B, fr=0xe8, al=327, mk=181`, + retail
// tail order 430, + inline `local_14` and `local_6`-first 424, + 2-site object/tag, fallback-copy or listener inline
// helpers 439 each, + two-step `2.0f`-last rotate 517), scalar velocity 432 (`2281 B, fr=0xec`), late `local_1` 444
// (`fr=0xe8`), direct `SOUND_SYSTEM->listeners[local_0]` 442 (`fr=0xec`), direct env indexing without `local_31` 466
// (`2290 B, fr=0xe8`), dropping `local_23` 466 (`2290 B, fr=0xe8`), inline `local_14` 465 (`2290 B, fr=0xe8`),
// `cluster_index` before `leaf_index` 439, `(byte)` mask cast 437, `local_4` first 446, file-local inline state getter
// 484, `s_player_state` cast 485, `real_point3d_set` 486, `listeners` local 484, fallback state order 499, two-step /
// `2.0f`-last / three-step rotate 547/491/534, `s_location` query ternary 504, seat-by-parent 486, post-`if` location
// 503/544, saved/restored `active` 497 (`mk=135`, dead load/store eliminated), file-local inline zone helpers (`signed
// char` / `z_idx`) 433/474 (+ full bundle 413/419); forms that spill the state pointer back to memory without keeping
// `NONE` split let `NONE` reclaim `EBX` (`0x1420f0` body 477, + `0x1427f0` 411, + two-step 505, + bundle 465; seat
// before `local_6` 472; `active` after zone 413; `local_6` before `local_13` 434; staged `i,j,k` cross 487 at `fr=0xe8`
// with `test bx, bx` and spilled `local_0`). Pairing the second `function_14ddc0` guard with any perturbation that
// spills the state pointer while keeping `NONE` split (single-arm field-wise `local_11` in vehicle 462 / fb1 518 / fb2
// 467, `cross3f` via `local_23->forward` 433, or velocity copy 459) recovers all five retail signatures simultaneously
// (`push edi`, loop-head `or esi, -1`, `test bx, bx`, both memory `cmovne`s, immediate `-1` compares, and verbatim first
// 110 insns); adding file-local inline `0x1420f0` + `0x1427f0` + retail tail + two-step `2.0f`-last rotate gives 470
// (`fr=0xec, mk=166`, matching all 60 insns of rotate 1; uniform `v*q` or `k+j+i` dot 470; cross-first two-step 458 at
// `fr=0xe8, 537/538` with all 85 tail insns verbatim); on the `local_11`-intact second-`0x14ddc0` + direct-lerp +
// file-local inline `0x16f3a0`/`0x1420f0`/`0x1427f0` + `2.0f`-last rotate + retail tail bundle (508/502/504/492, `k+j+i`
// with `local_26` 420), the dead `active` save/restore diagnostic reaches 496 (`2295 B, fr=0xec, al=275, mk=75`,
// matching rotate 2, `1.0f` in `xmm7`, all three velocity rows and the 89-insn tail verbatim; with `local_26` restored
// 524/518/508). Still BLOCKED-BY the state-pointer vs `local_4` spill competition on the second-`0x14ddc0` form,
// 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GA r156 (16 untried compiled single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at
// 2297/2290 B, +0x12, fr=0xe8, ins=538/538, al=368, mk=106; body unchanged). On the 336 base: `(byte)(1 << ...) & 3` +
// `vector3f_assign` velocity rescale 334 (`2293 B, fr=0xe8, mk=107`, -2 under bar); commuted `vector3f_assign` rescale
// and `vector3f_assign` rescale + `k,j,i` velocity rows both 335 (`2296 B`, -1 under bar); `vector3f_assign` inside
// `function_1275d8` and outer-scope `local_0`/`local_30` loop counters both tie 336 (identical code); `vector3f_assign`
// on `local_1->velocity` 424 (`2304 B, fr=0xe8, mk=96`), + `vector3f_assign` rescale 425 (`mk=95`), + all + `(byte)`
// mask 453 (`2298 B, fr=0xe8`); vector-first `j,k,i` dot with `* 2.0f` on right in single-line `function_1275d8` (alone
// or with `vector3f_assign`) 473 (`2306 B, fr=0xec`); 3-axis `.n[axis]` lerp loop 713 (`2474 B, fr=0xec`, stays a loop).
// On the second-`0x14ddc0` ternary base (all keep loop-head `NONE` split with immediate `-1` compares, state pointer
// still in `ESI` and `local_4` spilled): + `(byte)` mask + `vector3f_assign` rescale 436 (`2299 B, fr=0xec`); + single-
// exit outer guard + `vector3f_assign` rescale 437 (`2302 B, fr=0xec`); + `vector3f_assign` rescale/velocity/rotate 429
// (`2294 B, fr=0xe8`); + vector-first `j,k,i` dot + `vector3f_assign` rotate 445 (`2317 B, fr=0xe8, al=363, mk=143`);
// + 3-axis `.n[axis]` lerp loop 750 (`2497 B, fr=0xec`). Still BLOCKED-BY `local_4` spill / state-pointer competition,
// 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GA r158 (16 untried compiled single-file fast trials with all 9 matched peers 0x125b40, 0x220790, 0x11c120,
// 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336 at
// 2297/2290 B, +0x12, fr=0xe8, 538/538 insns; body unchanged). On the 336 base: existing `vector3f_assign` rescale +
// `dot3f` on all three velocity projection rows 434 (`2313 B, fr=0xe8`); existing `vector3f_scale` velocity rescale
// 477 (`2299 B, fr=0xe8`); `dot3f` on the three velocity rows alone 485 (`2327 B, fr=0xec`), on `arg_0->vector` in
// `function_1275d8` alone 531 (`2346 B, fr=0xf0`), and on both 532 (`2347 B, fr=0xf0`); existing `vector3d_from_points3d`
// + `vector3f_add_scaled` position lerp 492 (`2296 B, fr=0xec`); `local_4 != 0` tested second before the seat check
// 530 (`2300 B, fr=0xe8`); positive `g_4686c4 != NONE ? &state : NULL` ternary in both arms 555 (`2339 B, fr=0xe4`,
// `test bx, bx` with branchless `sete`/`dec`/`and` in place of `cmovne`); fetching `local_6` separately in all three
// leaf arms 583 (`2374 B, fr=0xec`). On the second-`0x14ddc0` ternary base (keeping loop-head `NONE` split with
// immediate `-1` compares): `local_4 != 0` second 440 (`2303 B, fr=0xec`); `dot3f` on velocity rows and
// `function_1275d8` 447 (`2312 B, fr=0xe8, +0xb`); `vector3f_scale` velocity rescale 479 (`2295 B, fr=0xe8, +0xb`);
// `vector3d_from_points3d` + `vector3f_add_scaled` lerp 507 (`2308 B, fr=0xe8, +0xb`); early `continue` on
// `!function_14ddc0(local_0)` 553 (`2312 B, fr=0xec`); `local_6` in all three leaf arms 572 (`2349 B, fr=0xec`);
// positive ternary `local_6` 576 (`2343 B, fr=0xe8`, `or esi, -1` + `test bx, bx` without `cmovne`). Still BLOCKED-BY
// `local_4` spill / state-pointer competition, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// Pair mode with the seat or parent test 583 each. Separate seat test 414, carry seat
// or parent and mode across state selection 572/590. At 572 BX and both conditional
// moves return but NONE leaves the loop head. Two predicates 414, combine without
// short circuit with or without locals 771/836.
// Separate query result 535, seed both inactive indices before the player test or
// in the inactive arm 566/591, only leaf or cluster early 528/523. Field copies
// from all four sources 536, with common publication and early or late defaults 513/542.
// Scale and translation loops 487/448, double factor 423. In-place scale through
// scale_particle_vector_2b 335 still spills all three products. NOT kept for one
// point, held as a patch. Snapshot projection to the listener or local 535/570,
// in-place projection on the local or listener 497/503 with each helper inlined.
// Finish each row on the destination in two or three steps 446/462, by axis 444/470.
// vector3f_assign for the pairs, final sums or both 451/442/451. All seven recover
// the left row's i + j pair before k but write six or nine components instead of three.
// M3 lane 13 r237 (fast screen with 0x125b40, 0x220790, 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and
// 0x11d950, all MATCH each run; control 336 at 2297/2290 B): `local_3` as `long const` 336; `local_6` declared once with
// the vectors and assigned in each arm 472 (2283 B); the vector and location locals declared ahead of `local_3` and
// `local_4` 336; the active-listener test held in a named bool 466 (2314 B); the velocity transform bound by
// reference instead of a pointer 336 (the 336s the same code). Body unchanged.
// The first mode still spills at ESP+0x80 with NONE in EBX. The scale test survives, with three write-backs.
// Missing second mode with a mask or the two accepted values 533/561, default mode 3 instead 541/561,
// select the masked bits 431, set the mode in the unit arm 559. Velocity components defined on each scale
// branch 440, selected separately 439 or through vector3f_assign 493. Reciprocal or unit weight on scalar
// inputs 378 (2291 bytes, 0xec frame), through vector3f_assign 396, in place 394.
// Rotate with a separately scaled input and vector3f_add 511 or a separately scaled axis 535. Staged cross
// with scaled input, two scaled terms, three scaled terms or accumulation before output all 1018, two calls.
// Admit the slot by conditional player index 541 or by the first mode 543. Both keep NONE in EBX. None kept.
// M3 lane GB r164 (12 untried compiled clean single-file fast trials with all 9 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats every run; control 336
// at 2297/2290 B, +0x12, fr=0xe8, ins=538/538; body unchanged). On the 336 base: `cross3f` ahead of `local_23->forward`
// 337 (`2297 B, fr=0xe8`); environment `fade` stored first ahead of reverb/occlusion 391 (`2297 B, fr=0xe8`);
// `local_32` count/pointer initialized ahead of the environment loop 394 (`2297 B, fr=0xe8`); `function_1275d8`
// parameter order `(q, out, v)` 463 (`2311 B, fr=0xec`); existing `dot3f_kij` inside `function_1275d8` 464 (`2311 B,
// fr=0xec`); `2.0f * (w * w) - 1.0f` with left-hand `local_2` and `k,j,i` stores in `function_1275d8` 468 (`2287 B,
// fr=0xe8`); existing `scale_vector_by_double` on `scale != 1.0f` 474 (`2295 B, fr=0xe8`); existing `dot3f_kij` on all
// three velocity rows (either argument order) 485 (`2327 B, fr=0xec`); `local_1->active = true` in the two outer active
// arms 496 (`2331 B, fr=0xe8`). On the second-`function_14ddc0` ternary base: + `cross3f` ahead of `forward`, fade
// first and two outer `active` stores 446 (`2300 B, fr=0xec`); + `dot3f_kij` on velocity rows and `function_1275d8` 546
// (`2350 B, fr=0xf0`). Every trial kept `local_4` spilled and both `cmovne`s. Still BLOCKED-BY `local_4` spill /
// loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// The first mode still spills at ESP+0x80 with NONE in EBX. The scale test survives, with three write-backs.
// Missing second mode with a mask or the two accepted values 533/561, default mode 3 instead 541/561,
// select the masked bits 431, set the mode in the unit arm 559. Velocity components defined on each scale
// branch 440, selected separately 439 or through vector3f_assign 493. Reciprocal or unit weight on scalar
// inputs 378 (2291 bytes, 0xec frame), through vector3f_assign 396, in place 394.
// Rotate with a separately scaled input and vector3f_add 511 or a separately scaled axis 535. Staged cross
// with scaled input, two scaled terms, three scaled terms or accumulation before output all 1018, two calls.
// Admit the slot by conditional player index 541 or by the first mode 543. Both keep NONE in EBX. None kept.
// M3 lane 5 r332 (fast screen with nine peers MATCH): the inactive arm's two NONE stores chained 336, or in the other
// order 336 (both same code); the listener-state pointer as one conditional expression in both arms 555 (2339 B);
// that pointer computed once ahead of the player test 543 (2274 B); the 0x155760 result declared after the
// vectors 336 (same code). Body unchanged.
// M3 lane 15 r236 (fast screen with the nine matched peers MATCH each run; control 336 at 2297/2290 B, +0x12): the two
// quaternion rotations in the other order (up first) 505 (2323 B, first +0x7); the object index typed dword 336 (same
// code); the parent object pointer read in place inside the unit-definition lookup 472 (2283 B); the position query's
// output point declared first in the vehicle arm 336 (same code); the transform pointer declared beside the listener
// pointer at the loop top 414 (2300 B). The allocator leaves the first mode result uncoloured (+28 at its call and +8
// at its test against -42 over the blocks it spans unread), so it stays in memory where retail gives it EBX. Body
// unchanged.
// M3 lane 1 r257 (fast screen with 0x125b40, 0x220790, 0x11c120, 0x16f3a0 and 0x14ddc0, MATCH each run; control 336 at
// 2297/2290 B, +0x12). All callees match now. Retail loads the velocity into XMM1 (a copy of i), XMM2 and XMM3 ahead of
// the scale test and scales it in registers with no write-back, so its velocity local has few references and sits at
// +0x44 above the 4-byte slots; ours writes the three scaled components back (16 references, density 1333, at +0x18).
// Forward and up tie at density 1416. The velocity read into three scalar locals, scaled in place and used in the three
// rows 447 (2300 B); the seat's scale read ahead of the position query 554 (2352 B); the velocity query after the
// location lookup and its fallback 436 (2291 B); the seat word named once for the test and the seat row 488 (2331 B);
// the unit definition pointer not named (cast in the seat row) 472 (2283 B). Body unchanged at 336.
// M3 lane 15 r247 (fast screens; control 336). Allocator reading: the 0x155760 result gets no register (its weight is
// not positive) because the loop-top NONE is one candidate across the player arm and counts in every block between
// the result's definition and its test. Forms: the velocity rows in plain axis order 336 (identical code); the
// 0x155760 result read ahead of the unit index 371; the position's zero stores dropped 433 (2268 B); the seat factor
// read ahead of the 0xcaf60 call 554 (2352 B); the rotation declared at the seat block top 336 (same code). Body
// unchanged at 336.
// M3 lane GA r180 (10 untried compiled clean single-file fast trials with all 14 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0, 0x11d950, 0x155760, 0xcaf60, 0xba1d0, 0x11bed0 and
// 0x18c060 MATCH and 0 caveats on 0x127400 every run; control 336 at 2297/2290 B, +0x12, fr=0xe8; body unchanged). On
// the 336 base: typing the player and object-header lookups through `s_player_datum` and `s_player_object_header`
// (`include/player_queries.h`) ties 336 (identical code); scalar velocity locals with `real_point3d_set` and retail's
// axis-dot orders 454 (`2306 B, fr=0xec`); `function_1275d8` using existing `cross3f(&arg_0->vector, arg_1, &cross)`
// with direct 3-term sums 519 (`2333 B, fr=0xfc`), as `__forceinline` with retail scalar expressions 526 (`2338 B,
// fr=0xf4`); `function_1275d8` returning `vector3f *` in `quaternion_transform_vector` style 535 (`2347 B, fr=0xec`).
// On the second-`function_14ddc0` ternary base (all keep loop-head `NONE` split with immediate `-1` compares, state
// pointer in `ESI` and `local_4` spilled): `(g_4e9bd4 + local_0)->state` pointer indexing 438 (`2303 B, fr=0xec`);
// `s_player_datum`/`s_player_object_header` + `local_0 != NONE && g_4686c4 != NONE` + scalar velocity +
// `real_point3d_set` + retail tail vector order 470 (`2287 B, fr=0xec`); `vector3f *`-returning `function_1275d8` 491
// (`2314 B, fr=0xec`); `__forceinline` `cross3f` `function_1275d8` with scalar velocity + `real_point3d_set` + retail
// tail 532 (`2336 B, fr=0xf4`) and alone 563 (`2361 B, fr=0xf4`). Still BLOCKED-BY `local_4` spill / state-pointer
// competition, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GA r191 (13 untried compiled clean single-file fast trials with all 14 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0, 0x11d950, 0x155760, 0xcaf60, 0xba1d0, 0x11bed0 and
// 0x18c060 MATCH and 0 caveats on 0x127400 every run; control 336 at 2297/2290 B, +0x12, fr=0xe8; body unchanged):
// top-level `const` on non-reassigned locals, unsigned `0xffffu` index masks across all five lookups, and left-hand
// `local_2 * (...)` alone in `function_1275d8` all tie 336 (identical code); reverse `k,j,i` velocity rescale and
// `j,k,i` velocity projection row order each 335 (`2296 B, fr=0xe8`, NOT kept: -1 under bar and statement order);
// reverse `z,y,x` position lerp and `local_23->up` ahead of `local_23->forward` each 340 (`2297 B, fr=0xe8`);
// countdown environment loop 428 (`2314 B, fr=0xe8`); explicit `bool`-to-`byte` ternary for `local_1->unknown07` 441
// (`2317 B, fr=0xe8`); `.n[0..2]` indexing on lerp/position-clear/velocity 454 (`2301 B, fr=0xec, +0x7`);
// `2.0f * (arg_0->w * arg_0->w) - 1.0f` alone in `function_1275d8` 473 (`2306 B, fr=0xec, +0x7`); named environment
// tag index with `if/else` reverb lookup 497 (`2340 B, fr=0xec, +0x7`); vehicle guard ordered seat, mode, parent 532
// (`2300 B, fr=0xe8`, drops `NONE` off `EBX` to immediate `-1` compares while keeping `local_4` spilled). Still
// BLOCKED-BY `local_4` spill / loop-head NONE split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane GB r194 (13 untried compiled clean single-file fast trials with all 9 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats on 0x127400 every run;
// control 336 at 2297/2290 B, +0x12, fr=0xe8; body unchanged). On the 336 base: dropping `local_19` so all four seat
// blend-weight reads are direct (keeping `local_26_x/y/z`) 475 (`2298 B, fr=0xe8`); reusing `local_19` at all four
// sites 493 (`2314 B, fr=0xe8`); existing `basis_dot_xzy` on all three velocity rows 485 (`2327 B, fr=0xec`) and inside
// `function_1275d8` 498 (`2334 B, fr=0xec`); existing `vector3d_from_points3d` + `point_offset_along_vector` lerp 492
// (`2296 B, fr=0xec`); `cross3f(&local_8, &local_23->forward, &local_23->left)` 522 (`2287 B, fr=0xe4`, recovers `test
// bx, bx` with `NONE` still in `EBX`). On the second-`function_14ddc0` ternary base: + `basis_dot_xzy` on velocity and
// `function_1275d8` + direct seat weight 429 (`2303 B, fr=0xec`); + `copy_vector` fallback velocity + `0x1427f0`-style
// scalar velocity + two-step `+=` rotate + retail `local_32` order 455 (`2295 B, fr=0xec`); + direct seat weight 492
// (`2305 B, fr=0xe8`); + `point_offset_along_vector` lerp 507 (`2308 B, fr=0xe8`); + `cross3f(&local_8,
// &local_23->forward, &local_23->left)` + scalar velocity 467 (`2280 B, fr=0xe8`, recovers `or esi, -1`, `test bx, bx`,
// both memory `cmovne`s and verbatim first 110 insns), + two-step `+=` rotate + retail `local_32` order 480 (`2264 B,
// fr=0xe4`, `537/538` insns, `ebp = edx+0x9c`), and with `local_23->up` ahead of `cross3f(&local_23->up,
// &local_23->forward, &local_23->left)` 521 (`2225 B, fr=0xe0`). Still BLOCKED-BY `local_4` spill / loop-head NONE
// split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// M3 lane 13 r258 (fast screens; control 336 at 2297/2290 B, first +0x12). Forms: the first 0x155760 result as a
// word 336; the mode mask test with its operands swapped and an explicit != 0 336; the three position blends with
// the base term first 336; the opening guard as two returns 336 (the 336s the same code); the listener's velocity
// through a named pointer 485 (2329 B); the parent index bound by reference 551 (2317 B). Body unchanged at 336;
// retail keeps the first 0x155760 result in EBX, where this body keeps NONE.
// M3 lane GB r197 (12 untried compiled clean single-file fast trials with all 9 matched peers 0x125b40, 0x220790,
// 0x11c120, 0x178c80, 0x16f3a0, 0x14ddc0, 0x14de70, 0x11d6a0 and 0x11d950 MATCH and 0 caveats on 0x127400 every run;
// control 336 at 2297/2290 B, +0x12, fr=0xe8; body unchanged). On the 336 base: retail operand order inside
// `function_1275d8` ties 336 (`2297 B, fr=0xe8`, identical code); reading `local_1->velocity_scale` directly at the
// scale test 422 (`2312 B, fr=0xe8`); saving `local_1->active` ahead of `function_14ddc0` and restoring it in `else`
// 431 (`2312 B, fr=0xe8`); copying `local_11` into `local_1` as one `s_location` struct 476 (`2299 B, fr=0xe8`);
// hoisting `SOUND_SYSTEM->listeners` ahead of the loop 485 (`2329 B, fr=0xec`). On the second-`function_14ddc0`
// ternary base: `local_0 != NONE && g_4686c4 != NONE` alone and retail operand order inside `function_1275d8` both
// 438 (`2303 B, fr=0xec`); late `function_ba1d0` after the location lookup and fallback 431 (`2268 B, fr=0xe8`,
// recovers `or esi, -1`, `test bx, bx`, and both memory `cmovne`s); retail-ordered scalar velocity locals 433 (`2281
// B, fr=0xec`), + `local_0 != NONE` + `s_location` struct copy 436 (`2315 B, fr=0xf0`); scaling a copied `vector3f`
// velocity local 459 (`2320 B, fr=0xf4`, also recovers `or esi, -1`, `test bx, bx`, and both memory `cmovne`s);
// saving/restoring `local_1->active` 497 (`2323 B, fr=0xec`). Still BLOCKED-BY `local_4` spill / loop-head NONE
// split, 0x16f3a0, 0x1420f0 and 0x1427f0. Body unchanged at 336.
// @retail 0x127400
void function_127400(bool arg_0)
{
	if (!g_4e6948 || !g_4e6948->flag1120)
		return;
	for (long local_0 = 0; local_0 < 4; local_0++)
	{
		s_sound_listener *local_1 = &SOUND_SYSTEM->listeners[local_0];
		if (function_14ddc0(local_0))
		{
			long local_3 = *(long *)(g_4e8c24->data + (function_14de70(local_0) & 0xffff) * 0x21c + 0x2c);
			short local_4 = (short)function_155760(local_0);
			vector3f local_7;
			vector3f local_8;
			point3f local_9;
			vector3f local_10;
			s_location local_11;
			if (local_3 != NONE && ((1 << function_155760(local_0)) & 3))
			{
				byte *local_13 = *(byte **)(g_4e0300->data + (local_3 & 0xffff) * 12 + 8);
				long local_14 = *(long *)(local_13 + 0x14);
				s_127401 const *local_6 = NULL;
				if (g_4686c4 != NONE)
					local_6 = (s_127401 const *)&g_4e9bd4[local_0].state;
				if (local_14 != NONE && *(short *)(local_13 + 0x1fc) != NONE && local_4 != 0)
				{
					byte *local_16 = *(byte **)(g_4e0300->data + (local_14 & 0xffff) * 12 + 8);
					s_unit_definition const *local_17 = (s_unit_definition const *)g_4e3b44[*(long *)local_16 & 0xffff].bytes;
					byte *local_18 = (byte *)local_17->unit.seats.address + *(short *)(local_13 + 0x1fc) * 0xb0;
					point3f local_20;
					function_caf60(local_3, &local_20);
					real local_19 = *(real *)(local_18 + 0x40);
					real local_26_x = local_6->field_0.x;
					local_9.x = (local_20.x - local_26_x) * *(real *)(local_18 + 0x40) + local_26_x;
					real local_26_y = local_6->field_0.y;
					local_9.y = (local_20.y - local_26_y) * *(real *)(local_18 + 0x40) + local_26_y;
					real local_26_z = local_6->field_0.z;
					local_9.z = (local_20.z - local_26_z) * *(real *)(local_18 + 0x40) + local_26_z;
					quaternionf local_21;
					function_11d6a0(&local_21, &local_6->field_20, (vector3f *)(local_13 + 0x180));
					function_11d950(g_4687cc, &local_21, &local_21, local_19);
					function_1275d8(&local_21, &local_6->field_20, &local_7);
					function_1275d8(&local_21, &local_6->field_2c, &local_8);
					function_ba1d0(local_3, &local_10, NULL);
					function_11bed0(&local_11, &local_9);
					if (local_11.cluster_index == NONE)
						local_11 = local_6->field_c;
				}
				else
				{
					local_7 = local_6->field_20;
					local_8 = local_6->field_2c;
					local_9 = local_6->field_0;
					local_10 = local_6->field_14;
					local_11 = local_6->field_c;
				}
			}
			else
			{
				s_127401 const *local_6 = NULL;
				if (g_4686c4 != NONE)
					local_6 = (s_127401 const *)&g_4e9bd4[local_0].state;
				local_7 = local_6->field_20;
				local_8 = local_6->field_2c;
				local_9 = local_6->field_0;
				local_10 = local_6->field_14;
				local_11 = local_6->field_c;
			}
			local_1->active = true;
			local_1->unknown07 = location_point_in_zone_inline(&local_11, &local_9, NULL);
			transform4x3f *local_23 = (transform4x3f *)&local_1->velocity_scale;
			local_23->scale = 1.0f;
			local_23->forward = local_7;
			cross3f(&local_8, &local_7, &local_23->left);
			local_23->up = local_8;
			local_23->position.x = 0.0f;
			local_23->position.y = 0.0f;
			local_23->position.z = 0.0f;
			local_23->position = local_9;
			if (local_23->scale != 1.0f)
			{
				real local_27 = 1.0f / local_23->scale;
				local_10.i *= local_27;
				local_10.j *= local_27;
				local_10.k *= local_27;
			}
			local_1->velocity.i = local_23->forward.j * local_10.j + local_23->forward.k * local_10.k + local_10.i * local_23->forward.i;
			local_1->velocity.j = local_23->left.i * local_10.i + local_23->left.j * local_10.j + local_23->left.k * local_10.k;
			local_1->velocity.k = local_23->up.j * local_10.j + local_23->up.k * local_10.k + local_23->up.i * local_10.i;
			local_1->leaf_index = local_11.leaf_index;
			local_1->cluster_index = local_11.cluster_index;
		}
		else
		{
			local_1->leaf_index = NONE;
			local_1->cluster_index = NONE;
		}
	}
	if (arg_0)
	{
		s_127402 local_29[2];
		for (long local_30 = 0; local_30 < 2; local_30++)
		{
			s_sound_environment *local_31 = &SOUND_SYSTEM->environments[local_30];
			local_29[local_30].field_0 = local_31->index == NONE ? &g_44a2a0 : (s_sound_driver_reverb *)g_4e3b44[local_31->index & 0xffff].bytes;
			local_29[local_30].field_4 = *(s_sound_driver_occlusion *)&local_31->unknown0c;
			local_29[local_30].field_14 = local_31->fade;
		}
		s_127403 local_32;
		local_32.field_0 = *g_468788;
		local_32.field_c = *g_4687a8;
		local_32.field_18 = *g_4687b0;
		local_32.field_24 = *g_4687a4;
		local_32.field_30 = 2;
		local_32.field_34 = local_29;
		function_220790((s_sound_listener const *)&local_32);
	}
}

#include "physical_memory.h"
void function_221900(real arg_0);
void looping_sound_controllers_update(void);
void function_21b0e0(bool arg_0);
long players_first_active_local_player(void);
void __stdcall function_221a70(long arg_0, s_voice_position_batch *arg_1);

/* the per-voice and per-channel value pointers of one spatialization pass, cleared before use
   (a plain memset of a local this large makes VC realign the frame with `and esp, -8`; retail's
   clears don't, and a clearing member function is the only form found that avoids it; a clearing
   constructor does too but changes 0x1c4590's registers through link-time code generation) */
struct s_voice_value_table
{
	vector3f *values[0x40];

	void clear()
	{
		memset(values, 0, sizeof(values));
	}
};

struct s_channel_value_table
{
	vector3f *values[0x80];

	void clear()
	{
		memset(values, 0, sizeof(values));
	}
};

// @retail 0x125b40
void function_125b40(void)
{
	if (SOUND_SYSTEM->initialized && SOUND_SYSTEM->hardware_available && SOUND_SYSTEM->enabled)
	{
		SOUND_SYSTEM->changing_pause = true;
		function_21ec00();
		s_sound_system_view *local_0 = SOUND_SYSTEM;
		if (local_0->enabled)
		{
			if (local_0->unknown7b && (!g_510c54->active || !g_510c54->unknown01))
			{
				local_0->changing_pause = true;
				local_0->unknown7b = false;
				for (long local_1 = 0; local_1 < SOUND_SYSTEM->voice_count; local_1++)
					sound_voice_restart_stream((short)local_1);
				looping_sound_controllers_synchronize(true);
				function_21f5a0();
				dword local_2 = GetTickCount();
				local_0 = SOUND_SYSTEM;
				local_0->field_14_2 = local_2;
				local_0->changing_pause = false;
			}
			function_21f360((s_sound_driver_channel_usage *)local_0);
			if (!local_0->unknown7b)
			{
				sound_system_update_time();
				local_0 = SOUND_SYSTEM;
			}
			function_221900(local_0->elapsed_time);
			function_127400(true);
			looping_sound_controllers_update();
			function_21b0e0(*(bool *)&SOUND_SYSTEM->unknown7e[0]);
			sound_voices_update_chunks();
			function_128020();
			function_1282d0();
			s_voice_position_batch local_5;
			local_5.count = 0;
			s_voice_value_table local_3;
			s_channel_value_table local_4;
			local_3.clear();
			local_4.clear();
			function_129100(&local_5, local_3.values, local_4.values);
			long local_6 = players_first_active_local_player();
			while (local_6 != NONE)
			{
				function_221a70(local_6, &local_5);
				local_6 = local_player_next_inline(local_6);
			}
			function_129380(local_3.values, local_4.values);
			function_1293f0();
			if (SOUND_SYSTEM->unknown7e[0])
				SOUND_SYSTEM->unknown7e[1]++;
		}
		function_21ee80();
		looping_sound_controllers_synchronize(false);
		SOUND_SYSTEM->unknown7e[0] = 0;
		SOUND_SYSTEM->changing_pause = false;
	}
	physical_memory_new_frame((s_physical_object *)g_50210c);
}
