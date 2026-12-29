/* Creating a capsule on the heap from its description. */

#ifndef PHYSLIB_CAPSULE_TYPE_CREATE_H
#define PHYSLIB_CAPSULE_TYPE_CREATE_H

class c_physlib_allocated_capsule;
struct s_physlib_rounded_primitive_settings;

/* Creates and returns a capsule on the heap from the description.
   The new capsule starts with one reference, which belongs to the caller. Construction stores
   the radius both in the shape and in the fourth component of each endpoint. */
c_physlib_allocated_capsule *__cdecl physlib_capsule_type_create(s_physlib_rounded_primitive_settings const &description);

#endif
