// @flags /O2 /Ob1 /arch:SSE /Gr
/* MATERIAL_IMPACT_RESPONSE.CPP: queries on the first local player, and the
   lookups of the globals' block at +0x150 of g_globals_tag (0xb4 byte elements) */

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

// Checks whether the first local player has enabled inverted look on the controller.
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

// Returns the look pitch of the first local unit in radians, or zero without a unit.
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

/* the 0xb4 byte elements of the block at +0x150 of g_globals_tag */
struct s_globals_element_value
{
	long value;
	byte unknown04[4];
};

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

/* an index into a tag block, returned through memory */
class c_block_index
{
public:
	c_block_index(short index) : m_index(index) {}
	short m_index;
};

// Finds the first material with the requested key in a supplied globals table and returns its index or -1.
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
// Returns the global material with the given key, or null if the key is absent.
// @retail 0x188640
s_globals_element *global_material_get_by_key(long key)
{
	s_globals_element_block_view *globals = (s_globals_element_block_view *)g_globals_tag;

	long const *local_0 = &key;
	c_block_index local_1 = global_material_find_index(globals, *local_0);
	return globals_element_get(globals, local_1.m_index);
}

// Returns a global material record or null if its index is outside the material table.
// @retail 0x188690
s_globals_element *global_material_get_by_index(c_surface_material_index index)
{
	short const *local_0 = &index.m_index;
	long local_1 = *(long const volatile *)local_0;
	return globals_element_get((s_globals_element_block_view *)g_globals_tag, (short)local_1);
}
/* the entries of a seat's animations, by element of the globals block */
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

/* the first of the animation's entries (by type) for the element or its nearest
   parent that has one */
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

// Follows event fallbacks until a sound or effect list is populated, returning its index or -1.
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
						goto local_0;
					}
				}
				else
				{
					if (animation->second_count > 0)
					{
						goto local_0;
					}
				}
				goto local_1;
local_0:
				result = index;
				break;
local_1:;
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

// Finds a sound or effect in a tag using event fallbacks and the hit material hierarchy.
// @retail 0x188130
s_seat_animation_entry *material_effects_find_tag_entry(long tag_index, long index, long type, short element_index)
{
	return seat_animation_entry_find(tag_index, index, type, element_index);
}

/* the requested entry from the first tag found on the element or its parents
   that has one */
// @retail 0x1882d0
s_seat_animation_entry *material_effects_find_source_response(long type, c_surface_material_index element_index, long index, c_surface_material_index entry_element_index)
{
	c_surface_material_index local_0 = element_index;
	s_seat_animation_entry *result = NULL;

	while (globals_element_get((s_globals_element_block_view *)g_globals_tag, local_0.m_index) != NULL)
	{
		s_globals_element *element = globals_element_get((s_globals_element_block_view *)g_globals_tag, local_0.m_index);
		long tag_index = element->tag_index;
		if (tag_index != NONE)
		{
			result = seat_animation_entry_find(tag_index, index, type, entry_element_index.m_index);
		}
		local_0 = c_surface_material_index(element->parent_index);
		if (result)
		{
			break;
		}
	}
	return result;
}

// Returns the camera distance limit for playing a given kind of material effect.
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

/* element_index starts the parent walk of material_effects_find_source_response's fallback lookup, and
   entry_element_index (the fifth argument, which retail reads into esi) is
   the element whose values and seat entries are looked up */
// @retail 0x1883e0
void material_effects_select_tags(long tag_index, bool ignore_distance, point3f const *point, c_surface_material_index element_index, c_surface_material_index entry_element_index, long index, long variant,
	long *first_value04, long *second_value04, long *first_value, long *second_value, long *first_value0c, long *second_value0c)
{
	s_globals_element *element = globals_element_get((s_globals_element_block_view *)g_globals_tag, entry_element_index.m_index);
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

/* a block index of NONE, read where a function takes a block index */
short g_surface_material_none = NONE;

dword vector3d_compress(vector3f const *vector);
#include "effect_new_from_impact.h"
long sound_play_relative_to_camera(s_sound_position const *position, long object_index, long tag_index, real scale);

// Spawns the selected effects just off the surface and plays the selected sounds at the contact point.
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

// Selects the living or dead biped material, falling back to the first model material or -1.
// @retail 0x1886d0
short *object_resolve_damage_material(long object_index, short *material_type)
{
	struct s_object_material_index { signed short material_index : 16; };
	s_object_material_index local_1;
	local_1.material_index = g_surface_material_none;
	s_unit_material_object *object = ((s_unit_material_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_unit_material_definition *definition = (s_unit_material_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

	if (object_try_get(object_index, 1))
	{
		if (TEST_FIELD_BIT(object->is_body_depleted))
		{
			local_1.material_index = definition->alternate_material_type;
		}
		else
		{
			local_1.material_index = definition->material_type;
		}
		if (local_1.material_index != g_surface_material_none)
		{
			goto local_0;
		}
	}
	if (definition->model_index != NONE)
	{
		s_unit_material_model *model = (s_unit_material_model *)g_tag_instances[definition->model_index & 0xffff].bytes;
		if (model->count)
		{
			local_1.material_index = model->entries->material_type;
		}
	}
local_0:
	*material_type = local_1.material_index;
	return material_type;
}