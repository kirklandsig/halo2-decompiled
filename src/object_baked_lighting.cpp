// @flags /O2 /arch:SSE /Gr
/* Finds the lighting that the structure stores for objects placed by the scenario. Also holds small helpers
   for flags, bit vectors and angles. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_iterator.h"

struct s_object_hdr
{
	dword tag_index;
	byte unknown04[0xa0];
	dword key;
	short subkey;
	byte object_kind;
	byte placement_source;
	byte unknownac[7];
	byte awake_count;
	byte unknownb4[0x1c];
	short match_index;
	byte unknownd2[0xf0 - 0xd2];
	real shield;
	byte unknownf4[0x104 - 0xf4];
	short shield_stun_ticks;
};

/* an element of the object headers (g_object_headers) */
struct s_object_header
{
	byte unknown00[8];
	s_object_hdr *object;
};

/* the start of an object's definition, for the one bit tested here */
struct s_tag_flags
{
	byte unknown00[3];
	unsigned char uses_baked_lighting : 1;
};

extern real const g_real_math_two_pi, g_math_real_pi;

// A full turn in radians. The original sets it at start-up from g_real_math_two_pi.
real g_angle_wrap_period = g_real_math_two_pi;
// Half a turn in radians. The original sets it at start-up from g_math_real_pi.
real g_angle_wrap_limit = g_math_real_pi;

// Stores in an object the index of the structure's lighting entry with the same placement identifier, or -1.
// The subkey counts only for placement source 0.
// @retail 0xbfd20
void object_match_baked_lighting(long object_index)
{
	s_object_header *headers = (s_object_header *)g_object_headers->data;
	s_structure_bsp_tag *globals = g_loaded_level_section;
	long header_index = object_index & 0xffff;
	s_object_hdr *object = headers[header_index].object;
	if (TEST_FIELD_BIT(g_tag_instances[(object->tag_index & 0xffff)].flags->uses_baked_lighting))
	{
		for (long i = 0; i < globals->count; i++)
		{
			s_match_entry const *entry = &globals->match_entries[i];
			bool match = true;
			match &= entry->object_type == object->object_kind;
			match &= entry->placement_source == object->placement_source;
			match &= entry->key == object->key;
			if (match && entry->placement_source == 0)
				match &= entry->subkey == object->subkey;
			if (match)
			{
				object->match_index = (short)i;
				return;
			}
		}
		object->match_index = NONE;
	}
	else
	{
		object->match_index = NONE;
	}
}

// @retail 0xbfe20
inline void dword_flag_set(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// @retail 0xbfe40
void word_flag_set(word *flags, long bit, bool value)
{
	bool const *value_reference = &value;
	if (*value_reference)
		*flags |= (word)(1 << bit);
	else
		*flags &= (word)~(1 << bit);
}

/* The original never inlines this bit test. */
__declspec(noinline) bool bit_vector_has_bit(const dword *flags, long bit);

// @retail 0xbfe60
inline bool bit_vector_has_bit(const dword *flags, long bit)
{
	return (flags[bit >> 5] & (1 << (bit & 31))) != 0;
}

struct s_bit_vector
{
	dword bits[8];

	__declspec(noinline) void invert_all_bits();
	__declspec(noinline) void clear_bits_from(long count);
	bool is_empty() const;
};

/* Inverts the bits, keeping only the first 8 bits of the last word. */
// @retail 0xbfe80
inline void s_bit_vector::invert_all_bits()
{
	for (long i = 0; i < 8; i++)
		bits[i] = ~bits[i];
	bits[7] &= 0xff;
}

/* Keeps the first count bits and clears the rest. The last word access requires a count from 1 to 256. */
// @retail 0xbfed0
inline void s_bit_vector::clear_bits_from(long count)
{
	long last = ((count + 31) >> 5) - 1;
	for (long i = last + 1; i < 8; i++)
		bits[i] = 0;
	long remainder = count & 31;
	dword mask = 0xffffffff;
	if (remainder > 0)
		mask >>= 32 - remainder;
	bits[last] &= mask;
}

// @retail 0xbff10
bool s_bit_vector::is_empty() const
{
	bool result = true;
	result &= bits[7] == 0;
	result &= (bits[6] == 0);
	result &= (bits[5] == 0);
	result &= (bits[4] == 0);
	result &= (bits[3] == 0);
	result &= (bits[2] == 0);
	result &= (bits[1] == 0);
	result &= (bits[0] == 0);
	return result;
}

// Adjusts a minus b by at most one turn. For angles within one turn of each other, the result
// lies between minus and plus half a turn, with either exact half turn returned as positive.
// @retail 0xbff60
inline real angle_subtract_wrapped(real a, real b)
{
	real d = a - b;
	if (d >= g_angle_wrap_limit)
		d -= g_angle_wrap_period;
	if (-g_angle_wrap_limit >= d)
		d = g_angle_wrap_period + d;
	return d;
}

// Checks whether the countdown that keeps a new object awake is still running.
// @retail 0xbfc90
bool object_is_settling_after_creation(long object_index)
{
	bool result = false;
	if (object_index != NONE)
	{
		if (((s_object_header *)g_object_headers->data)[object_index & 0xffff].object->awake_count > 0)
			result = true;
	}
	return result;
}

static __forceinline void object_short_set_ab(long object_index, short value)
{
    long clamped = value;
    s_record_pool *objects = g_object_headers;
    s_object_hdr *object = ((s_object_header *)objects->data)[object_index & 0xffff].object;
    if (clamped < 0) clamped = 0;
    else if (clamped > 0x7ffe) clamped = 0x7ffe;
    object->shield_stun_ticks = (short)clamped;
}

// Sets an object's shield and the ticks its recharge is held back for.
// @retail 0xbf830
void object_set_shield_vitality(long object_index, real shield, short value)
{
    s_record_pool *objects = g_object_headers;
    ((s_object_header *)objects->data)[object_index & 0xffff].object->shield = shield;
    object_short_set_ab(object_index, value);
}

// Finds the stored lighting entry of every object.
// @retail 0xbfcc0
void objects_match_baked_lighting(void)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
		object_match_baked_lighting(state.iterator.object_index);
}

struct s_object_model_definition_ab
{
    byte unknown00[0x38];
    long model_index;
};
struct s_model_pair_ab
{
    byte unknown00[4];
    long render_index;
    byte unknown08[4];
    long animation_index;
};
struct s_render_blocks_ab
{
    byte unknown00[0x74];
    long extra_geometry_count;
    byte unknown78[4];
    long section_group_count;
};

// Writes both tag indices only if the render model and animation tag exist. Even then, a lightmap
// lookup requires both extra geometry and section groups, so the function can still return false.
// @retail 0xbf9a0
bool object_get_lightmap_models(long object_index, long *render_index, long *animation_index)
{
    bool result = false;
    s_object_hdr *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    s_object_model_definition_ab *definition = (s_object_model_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
    if (definition->model_index != NONE)
    {
        s_model_pair_ab *model = (s_model_pair_ab *)g_tag_instances[definition->model_index & 0xffff].bytes;
        long render = model->render_index;
        if (render != NONE && model->animation_index != NONE)
        {
            s_render_blocks_ab *data = (s_render_blocks_ab *)g_tag_instances[render & 0xffff].bytes;
            result = data->extra_geometry_count > 0 && data->section_group_count > 0;
            *render_index = render;
            *animation_index = model->animation_index;
        }
    }
    return result;
}
