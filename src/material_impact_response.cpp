// @flags /O2 /Ob1 /arch:SSE /Gr
/* Global materials determine which sounds and effects play when objects touch a surface.
   Materials can inherit responses from their parents. This file also reads the first local
   player's look settings and pitch. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_sources.h"
#include "impacts.h"
#include "main_messages.h"
#include <math.h>

struct s_player_datum
{
	byte unknown00[0x24];
	long controller_index;
	byte unknown28[4];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

struct s_player_record
{
	byte unknown00[0x1a];
	bool is_look_inverted;
	byte unknown1b;
};

extern byte g_input_gamepad_globals[];

struct s_pitch_object
{
	byte unknown00[0x18c];
	vector3f vector;
};

struct s_object_header
{
	byte unknown00[8];
	s_pitch_object *object;
};

static inline s_player_datum *player_get(long player_index)
{
	return (s_player_datum *)g_player_records->data + (player_index & 0xffff);
}

// The first local player's controller supplies the setting. Without a controller the result is false.
// @retail 0x187ec0
bool player_control_is_look_inverted(void)
{
	bool result = false;
	long index = local_player_first_index();

	if (index != NONE)
	{
		long player_index = g_local_player_assignments->entries[index];
		long const &kept = player_index;
		long record_index = player_get(kept)->controller_index;
		if (record_index != NONE)
		{
			s_player_record record;
			record = ((s_player_record *)g_input_gamepad_globals)[record_index];
			result = record.is_look_inverted;
		}
	}
	return result;
}

// The first local player's pitch is in radians above the horizontal, or zero without a unit.
// @retail 0x187f30
real player_control_get_look_pitch(void)
{
	real result = 0.0f;
	long index = local_player_first_index();

	if (index != NONE)
	{
		long player_index = g_local_player_assignments->entries[index];
		bool const &valid = player_index != NONE;
		if (valid)
		{
			long unit_index = player_get(player_index)->unit_index;
			if (unit_index != NONE)
			{
				vector3f vector = ((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object->vector;
				real const &i = vector.i;
				real const &j = vector.j;
				real const &k = vector.k;
				result = (real)atan2(k, sqrt(i * i + j * j));
			}
		}
	}
	return result;
}

/* A material can supply seven sound variants and seven effect variants. */
struct s_globals_element_value
{
	long value;
	byte unknown04[4];
};

/* The material block at offset 0x150 in g_globals_tag holds records of 0xb4 bytes each. */
struct s_globals_element
{
	long key;
	byte unknown04[4];
	short parent_index;
	byte unknown0a[0x3c - 0xa];
	s_globals_element_value first_values[7];
	s_globals_element_value second_values[7];
	byte unknownac[4];
	long tag_index;
};

struct s_globals_element_block_view
{
	byte unknown00[0x150];
	long count;
	s_globals_element *elements;
};

/* The wrapper returns the block index through memory to match the original's code. */
class c_block_index
{
public:
	c_block_index(short index) : m_index(index) {}
	short m_index;
};

// The first matching material wins. A missing key returns NONE.
// @retail 0x1885f0
c_block_index global_material_find_index(s_globals_element_block_view const *globals, long key)
{
	long count = globals->count;
	short result = NONE;
	for (long index = 0; index < count; ++index)
	{
		if (key == globals->elements[index].key)
		{
			result = (short)index;
			break;
		}
	}
	return c_block_index(result);
}

static inline s_globals_element *globals_element_get(s_globals_element_block_view const *globals, short index)
{
	s_globals_element *result = NULL;

	if (index != NONE && index >= 0 && index < globals->count)
	{
		result = &globals->elements[index];
	}
	return result;
}

inline s_globals_element *global_material_get_by_key(long key);

// A missing key gives the same null result as an invalid material index.
// @retail 0x188640
s_globals_element *global_material_get_by_key(long key)
{
	s_globals_element_block_view *globals = (s_globals_element_block_view *)g_globals_tag;

	long const *key_ref = &key;
	c_block_index material_index = global_material_find_index(globals, *key_ref);
	return globals_element_get(globals, material_index.m_index);
}

// The 32-bit read of the 16-bit index matches the original's code.
// @retail 0x188690
s_globals_element *global_material_get_by_index(c_surface_material_index index)
{
	short const *index_field = &index.m_index;
	long raw_index = *(long const volatile *)index_field;
	return globals_element_get((s_globals_element_block_view *)g_globals_tag, (short)raw_index);
}

/* Each entry pairs a surface material with up to two tags. Type 1 can add a tag from the material. */
struct s_seat_animation_entry
{
	byte unknown00[4];
	long primary_tag_index;
	byte unknown08[4];
	long secondary_tag_index;
	byte unknown10[4];
	short element_index;
	byte type;
	byte unknown17;
};

/* Each event has separate lists of sounds and visual effects, in that order. */
struct s_seat_animation
{
	byte unknown00[8];
	long first_count;
	s_seat_animation_entry *first_entries;
	long second_count;
	s_seat_animation_entry *second_entries;
};

struct s_seat_animations
{
	long count;
	s_seat_animation *animations;
};

/* Type 0 selects sounds and type 1 selects effects. The first entry for the hit material wins.
   If it has none, the search tries its parents in order, nearest first. */
// @retail 0x187fe0
s_seat_animation_entry *material_effects_find_inherited_entry(long type, s_seat_animation const *animation, c_surface_material_index element_index)
{
	bool first = type == 0;
	s_seat_animation_entry *result = NULL;
	long count = first ? animation->first_count : animation->second_count;
	c_surface_material_index index = element_index;

	while (globals_element_get((s_globals_element_block_view *)g_globals_tag, index.m_index) != NULL)
	{
		s_globals_element *element = globals_element_get((s_globals_element_block_view *)g_globals_tag, index.m_index);

		for (long i = 0; i < count; i++)
		{
			s_seat_animation_entry *entry = first ? &animation->first_entries[i] : &animation->second_entries[i];
			if (entry->element_index == index.m_index)
			{
				result = entry;
				break;
			}
		}
		index = c_surface_material_index(element->parent_index);
		if (result)
			break;
	}
	return result;
}

// An event falls back only when its entire sound or effect list is empty or absent.
// The first event with entries supplies the index. If the chain runs out, the result is NONE.
// @retail 0x188090
long material_effects_resolve_event(long tag_index, long index, long type)
{
	long result = NONE;

	if (index != NONE)
	{
		s_seat_animations *animations = (s_seat_animations *)g_tag_instances[tag_index & 0xffff].bytes;
		do
		{
			if (index < animations->count)
			{
				s_seat_animation *animation = &animations->animations[index];
				if (type == 0)
				{
					if (animation->first_count > 0)
					{
						goto event_found;
					}
				}
				else
				{
					if (animation->second_count > 0)
					{
						goto event_found;
					}
				}
				goto try_fallback;
event_found:
				result = index;
				break;
try_fallback:;
			}

			long next = NONE;
			switch (index)
			{
			case 16:
				next = 15;
				break;
			case 17:
				next = 15;
				break;
			case 19:
				next = 16;
				break;
			case 20:
				next = 19;
				break;
			case 13:
				next = 14;
				break;
			}
			index = next;
		} while (index != NONE);
	}
	return result;
}

static inline s_seat_animation_entry *seat_animation_entry_find(long tag_index, long index, long type, short element_index)
{
	long animation_index = material_effects_resolve_event(tag_index, index, type);
	s_seat_animation_entry *result = NULL;

	if (animation_index != NONE)
	{
		s_seat_animations *animations = (s_seat_animations *)g_tag_instances[tag_index & 0xffff].bytes;
		result = material_effects_find_inherited_entry(type, &animations->animations[animation_index], c_surface_material_index(element_index));
	}
	return result;
}

// The event is chosen before the material search. A missing material cannot trigger another event.
// @retail 0x188130
s_seat_animation_entry *material_effects_find_tag_entry(long tag_index, long index, long type, short element_index)
{
	return seat_animation_entry_find(tag_index, index, type, element_index);
}

/* Each source material can have its own response tag. The search visits the source and then
   its parents, checking each tag for the hit material and its parents. */
// @retail 0x1882d0
s_seat_animation_entry *material_effects_find_source_response(long type, c_surface_material_index element_index, long index, c_surface_material_index entry_element_index)
{
	c_surface_material_index it = element_index;
	s_seat_animation_entry *result = NULL;

	while (globals_element_get((s_globals_element_block_view *)g_globals_tag, it.m_index) != NULL)
	{
		s_globals_element *element = globals_element_get((s_globals_element_block_view *)g_globals_tag, it.m_index);
		long tag_index = element->tag_index;
		if (tag_index != NONE)
		{
			result = seat_animation_entry_find(tag_index, index, type, entry_element_index.m_index);
		}
		it = c_surface_material_index(element->parent_index);
		if (result)
		{
			break;
		}
	}
	return result;
}

// The event sets the radius in world units. The distance check passes if any local camera is inside it.
// @retail 0x188370
real material_effects_get_distance_limit(long type)
{
	real result = 10.0f;

	switch (type)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
	case 8:
	case 9:
	case 10:
		result = 10.0f;
		break;
	case 11:
		result = 20.0f;
		break;
	case 12:
		result = 40.0f;
		break;
	case 13:
		result = 15.0f;
		break;
	case 14:
		result = 15.0f;
		break;
	case 15:
		result = 50.0f;
		break;
	case 16:
		result = 20.0f;
		break;
	case 17:
		result = 20.0f;
		break;
	case 18:
		result = 20.0f;
		break;
	case 19:
		result = 20.0f;
		break;
	case 20:
		result = 20.0f;
		break;
	}
	return result;
}

bool camera_observer_is_near_point(long mode, point3f const *point, real radius);

/* Each output pair holds a sound and an effect, with NONE for missing tags. Each lookup tries the
   supplied tag before the source material at element_index. The hit material at entry_element_index
   supplies the variant even when the matching entry belongs to a parent. */
// @retail 0x1883e0
void material_effects_select_tags(long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index, c_surface_material_index entry_element_index, long index, long variant,
	long *first_value04, long *second_value04, long *first_value, long *second_value, long *first_value0c, long *second_value0c)
{
	s_globals_element *element = globals_element_get((s_globals_element_block_view *)g_globals_tag, entry_element_index.m_index);
	/* Rolling (13) uses the sliding sound (14) but looks up its own effect first.
	   When a type 1 entry adds a material tag, both events use sound slot 3.
	   Rolling uses effect slot 4 and sliding uses effect slot 3. */
	long first_index = index == 13 ? 14 : index;
	long first04 = NONE;
	long second04 = NONE;
	long first = NONE;
	long second = NONE;
	long first0c = NONE;
	long second0c = NONE;

	if (ignore_distance || camera_observer_is_near_point(0, point, material_effects_get_distance_limit(index)))
	{
		s_seat_animation_entry *first_entry = NULL;
		s_seat_animation_entry *second_entry = NULL;

		if (tag_index != NONE)
		{
			first_entry = material_effects_find_tag_entry(tag_index, first_index, 0, entry_element_index.m_index);
			second_entry = material_effects_find_tag_entry(tag_index, index, 1, entry_element_index.m_index);
		}
		if (!first_entry)
		{
			first_entry = material_effects_find_source_response(0, element_index, first_index, entry_element_index);
		}
		if (!second_entry)
		{
			second_entry = material_effects_find_source_response(1, element_index, index, entry_element_index);
		}

		if (first_entry)
		{
			if (first_entry->type == 1 && variant != NONE)
			{
				if (index >= 13 && index <= 14)
				{
					first = element->first_values[3].value;
				}
				else
				{
					first = element->first_values[variant].value;
				}
			}
			first04 = first_entry->primary_tag_index;
			first0c = first_entry->secondary_tag_index;
		}
		if (second_entry)
		{
			if (second_entry->type == 1 && variant != NONE)
			{
				if (index >= 13 && index <= 14)
				{
					switch (index)
					{
					case 13:
						second = element->second_values[4].value;
						break;
					case 14:
						second = element->second_values[3].value;
						break;
					}
				}
				else
				{
					second = element->second_values[variant].value;
				}
			}
			second04 = second_entry->primary_tag_index;
			second0c = second_entry->secondary_tag_index;
		}
	}

	if (first_value04)
	{
		*first_value04 = first04;
	}
	if (second_value04)
	{
		*second_value04 = second04;
	}
	if (first_value)
	{
		*first_value = first;
	}
	if (second_value)
	{
		*second_value = second;
	}
	if (first_value0c)
	{
		*first_value0c = first0c;
	}
	if (second_value0c)
	{
		*second_value0c = second0c;
	}
}

/* Passing NONE as the source material limits the search to the supplied tag. */
short g_surface_material_none = NONE;

dword vector3d_compress(vector3f const *vector);
#include "effect_new_from_impact.h"
long sound_play_relative_to_camera(s_sound_position const *position, long object_index, long tag_index, real scale);

// Sounds and effects share a point 0.01 world units off the surface along its normal.
// The effect_value argument points to the direction of impact. The scale applies only to the sounds.
// @retail 0x188180
void material_effects_play(long tag_index, long object_index, long index, long variant, c_surface_material_index entry_element_index,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale)
{
	long first_values[3];
	long second_values[3];
	point3f effect_point;
	s_sound_position position;

	second_values[0] = NONE;
	second_values[1] = NONE;
	second_values[2] = NONE;
	first_values[0] = NONE;
	first_values[1] = NONE;
	first_values[2] = NONE;
	effect_point.x = forward->i * 0.01f + point->x;
	effect_point.y = forward->j * 0.01f + point->y;
	effect_point.z = forward->k * 0.01f + point->z;
	material_effects_select_tags(tag_index, false, point, c_surface_material_index(g_surface_material_none), entry_element_index, index, variant,
		&first_values[0], &second_values[0], &first_values[1], &second_values[1], &first_values[2], &second_values[2]);

	for (dword i = 0; i < sizeof(second_values) / sizeof(second_values[0]); i++)
	{
		if (second_values[i] != NONE)
		{
			effect_new_from_impact(&effect_point, (vector3f const *)effect_value, forward, second_values[i], 0, 0);
		}
	}

	position.position = effect_point;
	position.compressed_forward = vector3d_compress(forward);
	position.velocity = *g_real_math_zero_vector3d;
	position.location = *location;
	for (dword j = 0; j < sizeof(first_values) / sizeof(first_values[0]); j++)
	{
		if (first_values[j] != NONE)
		{
			sound_play_relative_to_camera(&position, object_index, first_values[j], scale);
		}
	}
}

struct s_unit_material_object
{
	long definition_index;
	byte unknown04[0x10a - 4];
	word flag0 : 1;
	word flag1 : 1;
	word is_body_depleted : 1;
	word unknown10a : 13;
};

struct s_unit_material_object_header
{
	byte unknown00[8];
	s_unit_material_object *object;
};

struct s_unit_material_definition
{
	byte unknown00[0x38];
	long model_index;
	byte unknown3c[0x280 - 0x3c];
	short material_type;
	short alternate_material_type;
};

struct s_unit_material_model
{
	byte unknown00[0x60];
	long count;
	struct
	{
		byte unknown00[0xce];
		short material_type;
	} *entries;
};

// A biped uses its alternate material when its body is depleted. Other objects and bipeds without
// a material use the first model entry, or NONE if there is no entry.
// @retail 0x1886d0
short *object_resolve_damage_material(long object_index, short *material_type)
{
	struct s_object_material_index { signed short material_index : 16; };
	s_object_material_index resolved;
	resolved.material_index = g_surface_material_none;
	s_unit_material_object *object = ((s_unit_material_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_unit_material_definition *definition = (s_unit_material_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

	if (object_try_get(object_index, 1))
	{
		if (TEST_FIELD_BIT(object->is_body_depleted))
		{
			resolved.material_index = definition->alternate_material_type;
		}
		else
		{
			resolved.material_index = definition->material_type;
		}
		if (resolved.material_index != g_surface_material_none)
		{
			goto return_material;
		}
	}
	if (definition->model_index != NONE)
	{
		s_unit_material_model *model = (s_unit_material_model *)g_tag_instances[definition->model_index & 0xffff].bytes;
		if (model->count)
		{
			resolved.material_index = model->entries->material_type;
		}
	}
return_material:
	*material_type = resolved.material_index;
	return material_type;
}