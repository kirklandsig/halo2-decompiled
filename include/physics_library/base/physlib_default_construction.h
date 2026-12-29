/* Some physics objects and temporary arrays need a constructor that leaves their storage untouched. */

#ifndef PHYSLIB_DEFAULT_CONSTRUCTION_H
#define PHYSLIB_DEFAULT_CONSTRUCTION_H

/* Return the same pointer without writing to the object. */
void *__fastcall physlib_noop_constructor(void *object);

#endif
