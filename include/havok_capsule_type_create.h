/* Creating a capsule on the heap from its description. */

#ifndef HAVOK_CAPSULE_TYPE_CREATE_H
#define HAVOK_CAPSULE_TYPE_CREATE_H

class c_havok_allocated_capsule;
struct s_havok_rounded_primitive_settings;

/* Creates and returns a capsule on the heap from the description.
   The new capsule starts with one reference, which belongs to the caller. Construction stores
   the radius both in the shape and in the fourth component of each endpoint. */
c_havok_allocated_capsule *__cdecl havok_capsule_type_create(s_havok_rounded_primitive_settings const &description);

#endif
