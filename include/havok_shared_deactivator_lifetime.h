/* The shared deactivator and individually allocated instances both start with one reference and use the
   same cleanup when destroyed. */

#ifndef HAVOK_SHARED_DEACTIVATOR_LIFETIME_H
#define HAVOK_SHARED_DEACTIVATOR_LIFETIME_H

class c_havok_shared_deactivator;

/* Return a newly allocated deactivator that always keeps its body awake. */
c_havok_shared_deactivator *__cdecl havok_deactivator_create_no_sleep();

#endif
