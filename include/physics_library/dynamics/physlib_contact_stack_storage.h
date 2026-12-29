/* The narrow phase collects contacts in an array on the physics allocator's stack.
   It tests pairs whose bounds overlap, both at their current poses and in the search for the time of contact.
   If the array grows, the base frees the replacement block after the derived destructor returns the stack space. */

#ifndef PHYSLIB_CONTACT_STACK_STORAGE_H
#define PHYSLIB_CONTACT_STACK_STORAGE_H

#include "physlib_referenced_objects.h"

enum
{
	k_physlib_contact_buffer_entry_size = 0x30,
	k_initial_contact_buffer_capacity = 0x40
};

/* One contact in the layout of s_physlib_agent_contact_point in physlib_collision_output.h. */
struct s_physlib_contact_buffer_entry
{
	char bytes[k_physlib_contact_buffer_entry_size];
};

struct s_physlib_contact_scratch_array
{
	s_physlib_contact_buffer_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_contact_scratch_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_contact_scratch_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_contact_buffer_entry),
				k_physlib_array_block_tag);
		}
	}
};

struct s_physlib_stack_contact_array : s_physlib_contact_scratch_array
{
	s_physlib_contact_buffer_entry *stack_block;
	long stack_capacity;

	s_physlib_stack_contact_array(long capacity);
	~s_physlib_stack_contact_array();
};

#endif
