// @flags /O2 /GL-
// Physics entities store properties in an ordered array of keys and values.
// Removing a property closes the gap and preserves the order of the remaining entries.
#include "havok_components.h"
#include <stddef.h>

typedef char assert_property_word_size[(sizeof(s_havok_property_word) == 4) ? 1 : -1];
typedef char assert_property_record_size[(sizeof(s_havok_entity_property) == 8) ? 1 : -1];
typedef char assert_property_value_offset[(offsetof(s_havok_entity_property, m_value) == 4) ? 1 : -1];
typedef char assert_entity_properties_offset[(offsetof(hkEntity, m_properties) == 0x30) ? 1 : -1];
typedef char assert_entity_property_count_offset[(offsetof(hkEntity, m_property_count) == 0x34) ? 1 : -1];

// The first matching key supplies the return value. A missing key returns zero.
// @retail 0x3123a0
s_havok_property_word hkEntity::entity_property_erase(dword key)
{
    // The separate volatile read of the search bound matches the original code.
    long count = *(long volatile *)&m_property_count;
    for (long i = 0; i < count; ++i)
    {
        if (m_properties[i].m_key == key)
        {
            s_havok_entity_property removed = m_properties[i];
            --m_property_count;
            for (long j = i; j < m_property_count; ++j)
            {
                m_properties[j] = m_properties[j + 1];
            }
            return removed.m_value;
        }
    }
    return s_havok_property_word(0);
}
