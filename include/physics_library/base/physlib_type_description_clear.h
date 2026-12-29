/* The callback that sets a type description to its defaults, which are all zero. A type description is the record of
   eight fields that a type descriptor is created from. */

#ifndef PHYSLIB_TYPE_DESCRIPTION_CLEAR_H
#define PHYSLIB_TYPE_DESCRIPTION_CLEAR_H

struct s_physlib_type_description;

/* Sets all eight fields of the type description to zero. A null pointer has no effect. */
void __cdecl physlib_type_description_construct(s_physlib_type_description *description);

#endif
