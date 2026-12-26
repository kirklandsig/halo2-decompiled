// @flags /O2 /GL-
// Havok (third-party physics library): finding the points and properties of a contact constraint by contact
// id. The ids stay the same while the points change places. Both lookups require a live id,
// since they use its table entry directly as an array index.
#include "havok_constraint_manager.h"

#define k_havok_array_capacity_mask 0x7fffffff

enum
{
	k_free_contact_point_index = 0xff
};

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

// Appends every id in use to an array of 16-bit values. The index 0xff marks a free id.
// @retail 0x318f50
void s_havok_contact_id_map::collect(s_havok_growable_array *out) const
{
	for (long id = 0; id < size; ++id)
	{
		if (data[id] != k_free_contact_point_index)
		{
			if (out->size == (out->capacity_and_flags & k_havok_array_capacity_mask))
			{
				havok_array_double_capacity(out, sizeof(unsigned short));
			}
			((unsigned short *)out->data)[out->size] = (unsigned short)id;
			out->size++;
		}
	}
}

// Appends every contact id in use to out.
// @retail 0x318fa0
void c_havok_contact_constraint_manager::collect(s_havok_growable_array *out) const
{
	((s_havok_contact_id_map const *)&constraint.ids)->collect(out);
}
