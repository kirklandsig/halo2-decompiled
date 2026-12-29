// @flags /O2 /GL-
// The physics library's contact constraint manager collects live contact ids and looks up points and properties by id.
// The ids stay the same while the points change places. Both lookups require a live id because they use its table entry
// directly as an array index. Removal shifts later properties and updates their indices but leaves the geometry in
// place. Until processed refreshes it, point can return another contact's position and normal.
#include "physlib_constraint_manager.h"

enum
{
	k_free_contact_point_index = 0xff
};

// Returns the geometry in the current slot of a live contact ID.
// @retail 0x318f10
s_physlib_solver_contact_point *c_physlib_contact_constraint_manager::point(unsigned short id)
{
	return constraint.points.data + constraint.ids.data[id];
}

// Returns the material and solver properties for a live contact ID.
// @retail 0x318f30
s_physlib_contact_property *c_physlib_contact_constraint_manager::property(unsigned short id)
{
	return constraint.properties.data + constraint.ids.data[id];
}

// Appends every id in use to an array of 16-bit values. The index 0xff marks a free id.
// @retail 0x318f50
void s_physlib_contact_id_array::collect(s_physlib_growable_array *out) const
{
	for (long id = 0; id < size; ++id)
	{
		if (data[id] != k_free_contact_point_index)
		{
			if (out->size == (out->capacity_and_flags & k_physlib_array_capacity_mask))
			{
				physlib_array_double_capacity(out, sizeof(unsigned short));
			}
			((unsigned short *)out->data)[out->size] = (unsigned short)id;
			out->size++;
		}
	}
}

// Appends every contact id in use to out.
// @retail 0x318fa0
void c_physlib_contact_constraint_manager::collect(s_physlib_growable_array *out) const
{
	// s_physlib_contact_constraint_prefix is the view of the constraint whose ID array has collect.
	// The manager's contacts() gives the same view but requires a writable constraint.
	((s_physlib_contact_constraint_prefix const *)&constraint)->ids.collect(out);
}
