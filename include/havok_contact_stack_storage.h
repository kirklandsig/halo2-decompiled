/* The narrow phase tests pairs of bodies whose bounds overlap for contacts. It borrows stack space for the contacts
   both when it tests the bodies' current poses and when it searches for the time of contact. If the array grows,
   the base frees the replacement block after the derived destructor returns the stack space. */

#ifndef HAVOK_CONTACT_STACK_STORAGE_H
#define HAVOK_CONTACT_STACK_STORAGE_H

#include "havok_referenced_objects.h"

enum
{
	k_havok_contact_buffer_entry_size = 0x30,
	k_initial_contact_buffer_capacity = 0x40
};

struct s_havok_contact_buffer_entry
{
	char bytes[k_havok_contact_buffer_entry_size];
};

struct s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_contact_scratch_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_contact_scratch_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_contact_buffer_entry),
				k_havok_array_block_tag);
		}
	}
};

struct s_havok_stack_contact_array : s_havok_contact_scratch_array
{
	s_havok_contact_buffer_entry *stack_block;
	long stack_capacity;

	s_havok_stack_contact_array(long capacity);
	~s_havok_stack_contact_array();
};

#endif
