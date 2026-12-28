/* The callback that sets a type description to its defaults, which are all zero. A type description is the
   record of eight fields that a Havok type descriptor is created from. */

#ifndef HAVOK_TYPE_DESCRIPTION_CLEAR_H
#define HAVOK_TYPE_DESCRIPTION_CLEAR_H

struct s_havok_type_description;

/* Sets all eight fields of the type description to zero. A null pointer has no effect. */
void __cdecl havok_type_description_construct(s_havok_type_description *description);

#endif
