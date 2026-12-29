/* A query can report contacts one at a time or save them all in an array. */

#ifndef HAVOK_QUERY_COLLECTOR_H
#define HAVOK_QUERY_COLLECTOR_H

#include "globals.h"
#include "havok_contact_array.h"
#include "havok_contact_presence.h"

struct s_batch_contact;

// The base releases eight bytes. The array collector releases its entries separately.
class c_query_collector
{
public:
	virtual ~c_query_collector() {}
	virtual void collect(s_batch_contact const *) = 0;
	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, sizeof(c_query_collector), k_havok_query_callback_tag);
	}
	real maximum_distance; // Ground and closest point queries start with FLT_MAX.
};

// data points to s_havok_stored_contact records. The high bit of capacity marks the caller's
// eight slots as borrowed. The destructor frees only storage the array owns.
struct s_query_collector_entries
{
	void *data;
	long count;
	dword capacity_and_flags;
	~s_query_collector_entries()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask) * k_query_contact_entry_size,
				k_havok_array_block_tag);
		}
	}
};

class c_query_array_collector : public c_query_collector
{
public:
	virtual ~c_query_array_collector();
	/* Appends each contact to the entry array.
	   Explosion damage uses the closest point from these contacts to calculate falloff. */
	virtual void collect(s_batch_contact const *contact)
	{
		// The writer sees the same entry array and the contact's two body pointers.
		((c_havok_contact_array_writer *)this)->havok_contact_array_append((s_havok_found_contact const *)contact);
	}
	byte gap_before_entries[8]; // The array starts at 0x10 in both views.
	// havok_component_closest_point.cpp defines the macro and the entries view below.
	// Its inline destructor uses sizeof(s_havok_stored_contact) to match the original's code.
#ifdef HAVOK_DISTANCE_CONTACT_ENTRIES
	s_query_collector_entries_view entries;
#else
	s_query_collector_entries entries;
#endif
};

CHECK_SIZE(c_query_collector, 8);
CHECK_SIZE(s_query_collector_entries, 0xc);
CHECK_OFFSET(c_query_array_collector, entries, 0x10);

#endif
