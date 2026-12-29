/* Constructs the empty description of the shared deactivator in the caller's storage without writing any
   fields. The shared deactivator keeps physics bodies awake and needs no settings. */

#ifndef PHYSLIB_SHARED_DEACTIVATOR_DEFAULTS_H
#define PHYSLIB_SHARED_DEACTIVATOR_DEFAULTS_H

void __cdecl physlib_shared_deactivator_init_description(void *storage);

#endif
