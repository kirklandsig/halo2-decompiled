// @flags /O2 /GL-
// Havok (third-party physics library): arrays that own their storage unless
// the top bit of their capacity is set.
#ifdef SWEEP_SHORT_STORAGE_H
// Tracks the storage, size, capacity and ownership of a list of short sweep indices.
// @retail 0x2e17d0
inline s_havok_sweep_index_array::~s_havok_sweep_index_array()
{
	if ((capacity & 0x80000000) == 0)
	{
		havok_allocator()->release(data, (capacity & 0x7fffffff) * 2, 0x12);
	}
}
#else
#include "sweep_short_storage.h"
#include "contact_array_storage.h"
#include "physics_allocator.h"
#include "axis_sweep_2e1090.h"

// Holds the sorted endpoints of all boxes on one axis.
// @retail 0x2e1800 destructor c_contact_id_storage

// Holds the sorted endpoints of all boxes on one axis.
// @retail 0x2e1830
s_havok_sweep_axis::s_havok_sweep_axis()
{
	data = 0;
	size = 0;
	capacity = 0x80000000;
}
#endif
