// @flags /O2 /GL-
// Sweep arrays use the high bit of capacity to mark storage they do not own.
// An empty axis starts with this bit set and no endpoint storage.

// havok_sweep_index_arrays.h includes this file again to supply the inline destructor.
#ifdef HAVOK_SWEEP_INDEX_ARRAYS_H
// @retail 0x2e17d0
inline s_havok_sweep_index_array::~s_havok_sweep_index_array()
{
	if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		havok_allocator()->release(data, (capacity_and_flags & k_havok_array_capacity_mask) * (long)sizeof(*data),
			k_havok_array_block_tag);
	}
}
#else
#include "havok_sweep_index_arrays.h"
#include "contact_array_storage.h"
#include "physics_allocator.h"
#include "havok_axis_sweep.h"

// @retail 0x2e1800 destructor c_contact_id_storage

// @retail 0x2e1830
s_havok_sweep_axis::s_havok_sweep_axis()
{
	data = 0;
	size = 0;
	capacity_and_flags = k_havok_array_unowned_flag;
}
#endif
