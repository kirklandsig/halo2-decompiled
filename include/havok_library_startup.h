/* Physics startup supplies the allocator, streams and error handler that registered services use. */

#ifndef HAVOK_LIBRARY_STARTUP_H
#define HAVOK_LIBRARY_STARTUP_H

/* Always returns 0. Repeated calls leave the installed services in place. */
int __cdecl havok_library_start_up();

#endif
