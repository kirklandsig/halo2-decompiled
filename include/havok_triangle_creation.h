/* Havok builds triangle collision shapes at run time from a description that holds three corners, a
   collision radius and a user value. */

#ifndef HAVOK_TRIANGLE_CREATION_H
#define HAVOK_TRIANGLE_CREATION_H

class c_havok_allocated_triangle;
struct s_havok_triangle_creation_info;

/* Initializes 64 bytes of caller-supplied storage with all three corners at the origin, a zero user value
   and the default convex radius of 0.05 in local distance units. */
void __cdecl havok_triangle_type_init_description(void *memory);

/* Returns a new triangle with the supplied user value, radius and three corners. */
c_havok_allocated_triangle *__cdecl havok_triangle_type_create(s_havok_triangle_creation_info const &info);

#endif
