/* The memory of the user interface. */

#ifndef USER_INTERFACE_ALLOCATOR_H
#define USER_INTERFACE_ALLOCATOR_H

class c_user_interface_allocator;

/* Allocates a block from the user interface's heap, or returns null when there is no room. */
void *__stdcall user_interface_memory_allocate(unsigned int size);

extern c_user_interface_allocator g_ui_pool_allocator;

#endif
