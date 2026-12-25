/* Physics shutdown releases the registered services and streams while the allocator is still available. */

#ifndef HAVOK_LIBRARY_SHUTDOWN_H
#define HAVOK_LIBRARY_SHUTDOWN_H

int __cdecl havok_library_shut_down();

extern unsigned char g_havok_library_started;

#endif
