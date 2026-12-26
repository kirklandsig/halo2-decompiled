// @flags /O2 /GL-
// Physics entities store properties in an ordered array of keys and values.
// Removing a property closes the gap and preserves the order of the remaining entries.
#include "havok_components.h"
#include "layout_checks.h"

CHECK_SIZE(s_havok_property_word, 4);
CHECK_SIZE(s_havok_entity_property, 8);
CHECK_OFFSET(s_havok_entity_property, stored_setting, 4);
CHECK_OFFSET(hkEntity, m_properties, 0x30);
CHECK_OFFSET(hkEntity, m_property_count, 0x34);

// Removes the first property with the given key and returns its stored value.
// Returns zero if the key is absent.
// @retail 0x3123a0
s_havok_property_word hkEntity::entity_property_erase(dword key)
{
	// The separate volatile read of the search bound matches the original code.
	long count = *(long volatile *)&m_property_count;
	for (long i = 0; i < count; ++i)
	{
		if (m_properties[i].key == key)
		{
			s_havok_entity_property removed = m_properties[i];
			--m_property_count;
			for (long j = i; j < m_property_count; ++j)
			{
				m_properties[j] = m_properties[j + 1];
			}
			return removed.stored_setting;
		}
	}
	return s_havok_property_word(0);
}
