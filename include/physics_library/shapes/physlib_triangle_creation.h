/* The physics library builds triangle collision shapes at run time from a description that holds
   three corners, a collision radius and a user value. */

#ifndef PHYSLIB_TRIANGLE_CREATION_H
#define PHYSLIB_TRIANGLE_CREATION_H

class c_physlib_allocated_triangle;
struct s_physlib_triangle_creation_info;

/* Initializes 64 bytes of caller-supplied storage with all three corners at the origin, a zero user value
   and the default convex radius of 0.05 in local distance units. */
void __cdecl physlib_triangle_type_init_description(void *memory);

/* Returns a new triangle with the supplied user value, radius and three corners. */
c_physlib_allocated_triangle *__cdecl physlib_triangle_type_create(s_physlib_triangle_creation_info const &info);

#endif
