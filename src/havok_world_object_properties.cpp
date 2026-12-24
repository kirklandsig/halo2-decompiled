// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's settings into a
// description and back.
#include "havok_world_object_descriptions.h"
#include "havok_components.h"

ELEMENTS_2D91D0(s_havok_entity_property_array, s_havok_entity_property);
typedef char assert_array_312530_size[(sizeof(s_havok_entity_property_array) == sizeof(s_havok_array)) ? 1 : -1];

// Copies the shape, broad phase type, collision filter and properties into the object description.
// @retail 0x312430
void c_havok_object_property_view::havok_world_object_get_description(s_havok_world_object_description *description) const
{
	description->collision_shape = collision_shape;
	description->broadphase_type = broadphase_type;
	description->pairs.ensure_capacity(pairs.size);
	for (int i = 0; i < pairs.size; i++)
	{
		description->pairs.append_unchecked(&pairs.data[i]);
	}
	description->collision_filter = collision_filter;
}

// Capture the pair and destination before either store: the first write can
// alias the array header. Retail uses the same destination for both words.
// @retail 0x3124c0
void c_havok_object_property_view::havok_world_object_apply_properties(s_havok_world_object_description const *description)
{
	if (collision_filter != description->collision_filter)
	{
		collision_filter = description->collision_filter;
	}
	pairs.resize(description->pairs.size);
	for (int i = 0; i < description->pairs.size; i++)
	{
		s_havok_description_property saved;
		saved.key = description->pairs[i].key;
		saved.stored_setting = description->pairs[i].stored_setting;
		pairs[i] = saved;
	}
}

// @retail 0x312530
void hkEntity::entity_property_put(dword key, s_havok_property_word value)
{
	for (long i = 0; i < m_property_count; i++)
	{
		if (m_properties[i].m_key == key)
		{
			return;
		}
	}
	s_havok_entity_property property;
	property.m_key = key;
	property.m_value = value;
	((s_havok_entity_property_array *)&m_properties)->append_copy(property);
}
