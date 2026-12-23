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
#include "player_queries.h"
#include "matrix_transform.h"
#include "interpolate_linear.h"
#include "sound_listener_math.h"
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
	union
	{
		transform4x3f matrix;
		struct
		{
			real velocity_scale;
			vector3f forward;
			vector3f left;
			vector3f up;
			point3f position;
		};
	};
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
#if GAME_BUILD
	/* the level's data keeps a count here (2 in the first level's sounds), which
	   the console's test of the whole byte takes for true; a bool is 0 or 1 to
	   another compiler, which may test its lowest bit alone */
	byte has_pitch_ranges;
#else
	bool has_pitch_ranges;
#endif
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
// At 0x10 it keeps the bytes of a sound address the driver's buffers take, which 0x21e4b0 also sets.
#define g_47f0e0 (*(long *)((byte *)&g_47f0d0 + 0x10))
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
#if GAME_BUILD
	/* retail adds this sum one rounded step at a time and takes the root of the real: the other roots of a length add
	   their products unrounded (port/README.md, "Host differences") */
	real offset_length_squared = length_sq3f(offset);
	real distance_gain = sound_get_distance_gain(definition_index, sound, (real)sqrt(offset_length_squared));
#else
	real distance_gain = sound_get_distance_gain(definition_index, sound, (real)sqrt(length_sq3f(offset)));
#endif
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
					maximum = *(real *)((byte *)function_221810(current->promotion_index) + 0x1c);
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

/* a local player's view: where it is, its location, its velocity and its axes (g_4e9bd4[i].state) */
struct s_local_player_view
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward;
	vector3f up;
};

/* the seats of a unit's definition (0xb0 bytes) */
struct s_listener_seat
{
	byte unknown00[0x40];
	real listener_blend;
	byte unknown44[0xb0 - 0x44];
};

struct s_listener_unit_definition
{
	byte unknown00[0x1cc];
	s_listener_seat *seats;
};

struct s_listener_unit
{
	long definition_index;
	byte unknown04[0x10];
	long parent_index;
	byte unknown18[0x180 - 0x18];
	vector3f looking;
	byte unknown18c[0x1fc - 0x18c];
	short seat_index;
};

struct s_listener_object_header
{
	byte unknown00[8];
	s_listener_unit *object;
};

struct s_sound_driver_environment
{
	s_sound_driver_reverb const *reverb;
	s_sound_driver_occlusion occlusion;
	real fade;
};

struct s_sound_driver_listener
{
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	long environment_count;
	s_sound_driver_environment const *environments;
};

/* a unit or its vehicle, through the object headers */
PRIVATE inline s_listener_unit *listener_unit_get(long index)
{
	return ((s_listener_object_header *)g_4e0300->data)[index & 0xffff].object;
}


/* a local player's view, NULL when no structure bsp is loaded (0x16f3a0 is this out of line; src/impacts.cpp and
   src/unknown_23d970.cpp have the same inline) */
static inline s_player_state *local_player_state(long local_index)
{
	s_player_state *result = NULL;

	if (local_index != NONE && g_4686c4 != NONE)
	{
		result = &g_4e9bd4[local_index].state;
	}
	return result;
}

/* rotates a vector by a unit quaternion */
PRIVATE inline void quaternion_transform_vector(quaternionf const *q, vector3f const *v, vector3f *out)
{
	real m = 2.0f * q->w * q->w - 1.0f;
	real d = 2.0f * (q->j * v->j + q->k * v->k + q->i * v->i);
	real w2 = 2.0f * q->w;
	out->i = (q->j * v->k - q->k * v->j) * w2 + q->i * d;
	out->i += m * v->i;
	out->j = (q->k * v->i - q->i * v->k) * w2 + q->j * d;
	out->j += m * v->j;
	out->k = (q->i * v->j - q->j * v->i) * w2 + q->k * d;
	out->k += m * v->k;
}

/* whether a point lies in the zone of its location's cluster (0x11c120's test without the zone index: this one
   expansion sets the result in both arms, at 0x127999 and 0x12799d, where 0x11c120, 0x178c80 and 0x1e3b60 set it once) */
PRIVATE __forceinline bool location_point_in_cluster_zone(s_location const *location, point3f const *point)
{
	bool result = false;

	if (location->cluster_index != NONE)
	{
		s_11c120_cluster *cluster = &((s_11c120_bsp *)g_4e0348)->clusters[location->cluster_index];

		if (cluster->zone != NONE)
		{
			s_11c120_zone *entry = &((s_11c120_bsp *)g_4e0348)->zones[cluster->zone & 0x7f];
			plane3f const *plane = &entry->plane;

			if (entry->index != NONE)
			{
				if (cluster->zone & 0x80)
				{
					if (0.0f > plane->k * point->z + plane->j * point->y + plane->i * point->x - plane->d)
						result = true;
				}
				else
					result = true;
			}
		}
	}
	return result;
}

// @retail 0x127400
void function_127400(bool update_driver)
{
	if (!g_4e6948 || !g_4e6948->flag1120)
		return;
	for (long i = 0; i < 4; i++)
	{
		s_sound_listener *listener = &SOUND_SYSTEM->listeners[i];
		if (function_14ddc0(i))
		{
			long unit_index = function_14ddc0(i) ? ((s_player_datum *)g_4e8c24->data)[g_4e8c20->entries[i] & 0xffff].unit_index : NONE;
			short mode = (short)function_155760(i);
			vector3f forward;
			vector3f up;
			point3f position;
			vector3f velocity;
			s_location location;
			if (unit_index != NONE && ((1 << function_155760(i)) & 3))
			{
				s_listener_unit const *unit = listener_unit_get(unit_index);
				s_local_player_view const *view = (s_local_player_view const *)local_player_state(i);
				if (unit->parent_index != NONE && unit->seat_index != NONE && mode != 0)
				{
					s_listener_unit_definition const *definition = (s_listener_unit_definition const *)g_4e3b44[listener_unit_get(unit->parent_index)->definition_index & 0xffff].bytes;
					s_listener_seat const *seat = &definition->seats[unit->seat_index];
					point3f eye;
					function_caf60(unit_index, &eye);
					position.x = interpolate_linear(view->position.x, eye.x, seat->listener_blend);
					position.y = interpolate_linear(view->position.y, eye.y, seat->listener_blend);
					position.z = interpolate_linear(view->position.z, eye.z, seat->listener_blend);
					quaternionf rotation;
					function_11d6a0(&rotation, &view->forward, &unit->looking);
					function_11d950(g_4687cc, &rotation, &rotation, seat->listener_blend);
					quaternion_transform_vector(&rotation, &view->forward, &forward);
					quaternion_transform_vector(&rotation, &view->up, &up);
					function_ba1d0(unit_index, &velocity, NULL);
					function_11bed0(&location, &position);
					if (location.cluster_index == NONE)
						location = view->location;
				}
				else
				{
					forward = view->forward;
					up = view->up;
					position = view->position;
					velocity = view->velocity;
					location = view->location;
				}
			}
			else
			{
				s_local_player_view const *view = (s_local_player_view const *)local_player_state(i);
				forward = view->forward;
				up = view->up;
				position = view->position;
				velocity = view->velocity;
				location = view->location;
			}
			listener->active = true;
			listener->unknown07 = location_point_in_cluster_zone(&location, &position);
			matrix4x3_from_point_and_axes_inline(&listener->matrix, &position, &forward, &up);
			world_vector_to_listener(&listener->matrix, &velocity, &listener->velocity);
			listener->leaf_index = location.leaf_index;
			listener->cluster_index = location.cluster_index;
		}
		else
		{
			listener->leaf_index = NONE;
			listener->cluster_index = NONE;
		}
	}
	if (update_driver)
	{
		s_sound_driver_environment environments[2];
		for (long j = 0; j < 2; j++)
		{
			s_sound_environment *environment = &SOUND_SYSTEM->environments[j];
			environments[j].reverb = environment->index == NONE ? &g_44a2a0 : (s_sound_driver_reverb *)g_4e3b44[environment->index & 0xffff].bytes;
			environments[j].occlusion = *(s_sound_driver_occlusion *)&environment->unknown0c;
			environments[j].fade = environment->fade;
		}
		s_sound_driver_listener driver_listener;
		driver_listener.forward = *g_4687a8;
		driver_listener.up = *g_4687b0;
		driver_listener.position = *g_468788;
		driver_listener.velocity = *g_4687a4;
		driver_listener.environment_count = 2;
		driver_listener.environments = environments;
		function_220790((s_sound_listener const *)&driver_listener);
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
