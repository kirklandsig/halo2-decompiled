/* Declares the factory for a standalone physics deactivator that keeps bodies from sleeping. The shared
   deactivator and individually allocated instances both start with one reference and use the same cleanup
   when destroyed. */

#ifndef PHYSLIB_SHARED_DEACTIVATOR_LIFETIME_H
#define PHYSLIB_SHARED_DEACTIVATOR_LIFETIME_H

class c_physlib_shared_deactivator;

/* Return a separate instance that votes against sleep in both tests. */
c_physlib_shared_deactivator *__cdecl physlib_deactivator_create_no_sleep();

#endif
