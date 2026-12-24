// @flags /O2 /GL-
// Contact-id indirection and collection. This is only the accessed storage
// prefix, not a reconstructed virtual interface or complete object layout.
#include "havok_constraint_manager.h"
// @retail 0x318f10
s_havok_stored_contact_point *c_havok_contact_constraint_manager::point(unsigned short id)
{
	return (s_havok_stored_contact_point *)constraint.points.data + constraint.ids.data[id];
}
// @retail 0x318f30
s_havok_contact_properties *c_havok_contact_constraint_manager::property(unsigned short id)
{
	return (s_havok_contact_properties *)constraint.properties.data + constraint.ids.data[id];
}
// @retail 0x318f50
void s_havok_contact_id_map::collect(s_havok_growable_array *out) const
{
	for (long i = 0; i < size; ++i)
	{
		if (data[i] != 0xff)
		{
			if (out->size == (out->capacity_and_flags & 0x7fffffff))
				havok_array_double_capacity(out,2);
			((unsigned short *)out->data)[out->size] = (unsigned short)i;
			out->size++;
		}
	}
}
// @retail 0x318fa0
void c_havok_contact_constraint_manager::collect(s_havok_growable_array *out) const
{
	((s_havok_contact_id_map const *)&constraint.ids)->collect(out);
}
