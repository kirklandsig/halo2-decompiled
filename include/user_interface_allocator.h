/* The interface heap supplies memory for screens and the record pools behind their lists. */

#ifndef USER_INTERFACE_ALLOCATOR_H
#define USER_INTERFACE_ALLOCATOR_H

#include "data_array.h"

/* Allocates and frees blocks in the interface heap through c_data_allocator.
   UI record pools use it, and the session browser passes it to a session search. */
class c_user_interface_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block);
};

extern c_user_interface_allocator g_ui_pool_allocator;

/* Allocates size bytes from the interface heap. If there is no room, the function itself frees the
   screens that are on their way out and tries once more. Returns null if the second allocation fails. */
void *__stdcall user_interface_memory_allocate(unsigned int size);

#endif
