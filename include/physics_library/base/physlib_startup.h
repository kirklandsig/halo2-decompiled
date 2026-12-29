/* Physics startup supplies the allocator, streams and error handler that registered services use. */

#ifndef PHYSLIB_STARTUP_H
#define PHYSLIB_STARTUP_H

/* Install the allocator, streams and error handler, create the registered services and run the startup service.
   Repeated calls leave the installed services in place. Always return zero. */
int __cdecl physlib_start_up();

#endif
