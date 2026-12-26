/* Physics shutdown releases the registered services and streams while the allocator is still available. */

#ifndef HAVOK_LIBRARY_SHUTDOWN_H
#define HAVOK_LIBRARY_SHUTDOWN_H

extern unsigned char g_havok_library_started;

/* Clear the services and allocator once per startup. Return zero even if the library was already stopped. */
int __cdecl havok_library_shut_down();

#endif
