/* The interface heap supplies memory for screens and the record pools behind their lists. */

#ifndef USER_INTERFACE_ALLOCATOR_H
#define USER_INTERFACE_ALLOCATOR_H

#include "data_array.h"

/* The browser passes this allocator to a search as a c_data_allocator. */
class c_user_interface_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block);
};

extern c_user_interface_allocator g_ui_pool_allocator;

/* Requests size bytes. If space runs out, release outgoing screens and try once more.
   Returns null if the second allocation fails. */
void *__stdcall user_interface_memory_allocate(unsigned int size);

#endif
