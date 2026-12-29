// @flags /O2 /arch:SSE /Gr
/* Finds the lighting computed when the map was made for objects placed by the scenario.
   Start at objects_match_baked_lighting. object_get_lightmap_models checks whether an object's models
   have the data used to look up lighting at a collision hit.
   Also tells whether a new object is still kept awake, sets an object's shield and recharge delay,
   and provides helpers for flags, animation node masks and angles. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "object_iterator.h"
#include "object_datum.h"
#include "placement_identifier.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "animation_sampling.h"
#include "angles.h"
#include "bit_vector.h"

enum
{
	k_maximum_temporary_shield_stun_ticks = 0x7ffe, // The next value means permanent stun.
	k_bit_vector_word_shift = 5,
	k_bits_per_vector_word = 1 << k_bit_vector_word_shift,
	k_vector_word_bit_mask = k_bits_per_vector_word - 1,
	k_last_node_word_mask = 0xff
};

#define k_all_vector_bits 0xffffffff

// The start of s_object_definition, viewed to read one bit: bit 8 of the flags word at offset 2.
// Objects of a definition with this bit look for an entry in the level's baked lighting.
struct s_tag_flags
{
	byte unknown00[3];
	unsigned char uses_baked_lighting : 1;
};

extern real const g_math_real_pi;

// A full turn in radians. The original sets it at start-up from g_real_math_two_pi.
real g_angle_wrap_period = g_real_math_two_pi;
// Half a turn in radians. The original sets it at start-up from g_math_real_pi.
real g_angle_wrap_limit = g_math_real_pi;

// Stores the index of the first matching lighting entry in the loaded structure, the section of the level in
// memory. object_lighting_for_drawing gives the object that entry's light unless a script lights it. The object type,
// placement source and placement ID must match. For _placement_source_with_origin_bsp, the structure
// where the object originated must also match. Stores NONE if the definition does not use baked
// lighting or no entry matches.
// @retail 0xbfd20
void object_match_baked_lighting(long object_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_structure_bsp_tag *structure = g_loaded_level_section;
	long header_index = object_index & k_object_pool_index_mask;
	s_object_common_datum *object = headers[header_index].object;
	if (TEST_FIELD_BIT(g_tag_instances[object->definition_index & k_tag_index_mask].flags->uses_baked_lighting))
	{
		for (long i = 0; i < structure->baked_lighting_count; i++)
		{
			s_baked_lighting_entry const *entry = &structure->baked_lighting_entries[i];
			bool match = true;
			match &= entry->object_type == object->object_type;
			match &= entry->placement_source == object->placement_source;
			match &= entry->placement_id == (dword)object->unique_id;
			if (match && entry->placement_source == _placement_source_with_origin_bsp)
				match &= entry->origin_bsp_index == object->origin_bsp_index;
			if (match)
			{
				object->baked_lighting_index = (short)i;
				return;
			}
		}
		object->baked_lighting_index = NONE;
	}
	else
	{
		object->baked_lighting_index = NONE;
	}
}

// Sets or clears one bit of a dword.
// @retail 0xbfe20
inline void dword_flag_set(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Sets or clears one bit of a word.
// @retail 0xbfe40
void word_flag_set(word *flags, long bit, bool value)
{
	// Taking the address keeps the flag value on the stack.
	bool const *value_reference = &value;
	if (*value_reference)
		*flags |= (word)(1 << bit);
	else
		*flags &= (word)~(1 << bit);
}

/* Returns true if the given bit is set in the array of dwords.
   The original never inlines this bit test. */
__declspec(noinline) bool bit_vector_has_bit(const dword *flags, long bit);

// Tells whether a bit is set in an array of dwords.
// @retail 0xbfe60
inline bool bit_vector_has_bit(const dword *flags, long bit)
{
	return (flags[bit >> (long)k_bit_vector_word_shift] & (1 << (bit & k_vector_word_bit_mask))) != 0;
}

// A mask with one bit for each node of an animated model. The pose builder in object_transforms.cpp uses the same
// mask without the noinline declarations, which stand to match the original's code.
struct s_bit_vector
{
	dword bits[k_animation_node_mask_words];

	__declspec(noinline) void invert_all_bits();
	__declspec(noinline) void clear_bits_from(long count);
	bool is_empty() const;
};

/* Inverts the bits, keeping only the first 8 bits of the last word. */
// @retail 0xbfe80
inline void s_bit_vector::invert_all_bits()
{
	for (long i = 0; i < k_animation_node_mask_words; i++)
		bits[i] = ~bits[i];
	bits[k_animation_node_mask_words - 1] &= (long)k_last_node_word_mask;
}

/* Keeps the first count bits and clears the rest. The last word access requires a count from 1 to 256. */
// @retail 0xbfed0
inline void s_bit_vector::clear_bits_from(long count)
{
	long last = ((count + (long)k_vector_word_bit_mask) >> (long)k_bit_vector_word_shift) - 1;
	for (long i = last + 1; i < k_animation_node_mask_words; i++)
		bits[i] = 0;
	long remainder = count & k_vector_word_bit_mask;
	dword mask = k_all_vector_bits;
	if (remainder > 0)
		mask >>= (long)k_bits_per_vector_word - remainder;
	bits[last] &= mask;
}

/* Tells whether no bit is set. */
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

// Returns angle minus reference_angle in radians, adjusted by at most one turn.
// For angles within one turn of each other, takes the shorter way around.
// Either exact half turn gives a positive result.
// @retail 0xbff60
inline real angle_subtract_wrapped(real angle, real reference_angle)
{
	real difference = angle - reference_angle;
	if (difference >= g_angle_wrap_limit)
		difference -= g_angle_wrap_period;
	if (-g_angle_wrap_limit >= difference)
		difference = g_angle_wrap_period + difference;
	return difference;
}

// Checks whether the countdown that keeps a new object awake is still running. NONE gives false.
// @retail 0xbfc90
bool object_is_settling_after_creation(long object_index)
{
	bool result = false;
	if (object_index != NONE)
	{
		if (OBJECT_DATUM_AT(object_index)->awake_ticks > 0)
			result = true;
	}
	return result;
}

// Sets the shield recharge delay to 0 through 32766 ticks, excluding permanent stun.
static __forceinline void object_set_shield_stun_ticks(long object_index, short stun_ticks)
{
	long clamped = stun_ticks;
	s_record_pool *objects = g_object_headers;
	s_object_common_datum *object = ((s_object_header_datum *)objects->data)[object_index & k_object_pool_index_mask].object;
	if (clamped < 0)
		clamped = 0;
	else if (clamped > k_maximum_temporary_shield_stun_ticks)
		clamped = k_maximum_temporary_shield_stun_ticks;
	object->shield_stun_ticks = (short)clamped;
}

// Sets an object's shield and the ticks its recharge is held back for.
// @retail 0xbf830
void object_set_shield_vitality(long object_index, real shield, short stun_ticks)
{
	s_record_pool *objects = g_object_headers;
	((s_object_header_datum *)objects->data)[object_index & k_object_pool_index_mask].object->shield_vitality = shield;
	object_set_shield_stun_ticks(object_index, stun_ticks);
}

// Finds each object's first matching baked lighting entry or sets its index to NONE.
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

// Gets the object's render and collision model indices and returns true if both models exist and
// the render model has at least one light transfer entry and one section triangle table.
// The game uses the vertex lighting weights and triangle tables to look up the lighting at a
// triangle hit by a collision trace.
// If either model is missing, both outputs stay unchanged. If both exist, the function writes both
// indices even when it returns false.
// @retail 0xbf9a0
bool object_get_lightmap_models(long object_index, long *render_index, long *collision_model_index)
{
	bool result = false;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		long render = model->render_model_index;
		if (render != NONE && model->collision_model_index != NONE)
		{
			s_render_model_tag_view *render_model = (s_render_model_tag_view *)g_tag_instances[render & k_tag_index_mask].bytes;
			result = render_model->light_transfer_count > 0 && render_model->section_triangles_count > 0;
			*render_index = render;
			*collision_model_index = model->collision_model_index;
		}
	}
	return result;
}
