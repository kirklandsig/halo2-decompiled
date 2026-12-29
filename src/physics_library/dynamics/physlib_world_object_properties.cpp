// @flags /O2 /GL-
// Entities and query volumes copy their collision settings and key-value properties to and from descriptions.
// Entities also use individual properties to link a body to its game component.
#include "physlib_world_object_descriptions.h"
#include "physlib_components.h"
#include "layout_checks.h"

PHYSLIB_GROWABLE_ARRAY(s_physlib_entity_property_array, s_physlib_entity_property);
CHECK_SIZE(s_physlib_entity_property_array, sizeof(s_physlib_array));

// Copies the shape, broad phase type, collision filter and properties into the description.
// The caller must supply an empty property list because the copy appends to it.
// @retail 0x312430
void c_physlib_object_property_view::physlib_world_object_get_description(s_physlib_world_object_description *description) const
{
	description->collision_shape = collision_shape;
	description->broadphase_type = broadphase_type;
	description->properties.ensure_capacity(properties.size);
	for (int i = 0; i < properties.size; i++)
	{
		description->properties.append_unchecked(&properties.data[i]);
	}
	description->collision_filter = collision_filter;
}

// Replaces only the filter and properties with those in the description.
// The constructor sets the shape and broad phase type separately.
// @retail 0x3124c0
void c_physlib_object_property_view::physlib_world_object_apply_properties(s_physlib_world_object_description const *description)
{
	if (collision_filter != description->collision_filter)
	{
		collision_filter = description->collision_filter;
	}
	properties.resize(description->properties.size);
	for (int i = 0; i < description->properties.size; i++)
	{
		// Both fields are read before either is written to match the original's code.
		s_physlib_description_property saved;
		saved.key = description->properties[i].key;
		saved.value = description->properties[i].value;
		properties[i] = saved;
	}
}

// Adds the property if its key is absent. An existing key keeps its value.
// Callers erase the key first when they need to replace it.
// @retail 0x312530
void c_physlib_entity_view::entity_property_put(dword key, s_physlib_property_word value)
{
	for (long i = 0; i < m_property_count; i++)
	{
		if (m_properties[i].key == key)
		{
			return;
		}
	}
	s_physlib_entity_property property;
	property.key = key;
	property.value = value;
	// The pointer, count and capacity starting at m_properties form a growable array.
	((s_physlib_entity_property_array *)&m_properties)->append_copy(property);
}
