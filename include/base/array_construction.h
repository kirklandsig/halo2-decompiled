/* Construct a row of objects in place, from the first element to the last. */

#ifndef ARRAY_CONSTRUCTION_H
#define ARRAY_CONSTRUCTION_H

typedef void *(__fastcall *constructor_proc)(void *element);

/* Call constructor on each of count elements in order. Advance by size bytes after each call.
   Ignore the constructor's return value. A zero count makes no calls. */
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor);

#endif
