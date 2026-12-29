/* Physics shutdown releases the registered services and streams while the allocator is still available. */

#ifndef PHYSLIB_SHUTDOWN_H
#define PHYSLIB_SHUTDOWN_H

extern unsigned char g_physlib_started;

/* Clear the services and allocator once per startup. Return zero even if the library was already stopped. */
int __cdecl physlib_shut_down();

#endif
