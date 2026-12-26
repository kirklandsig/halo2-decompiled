/* Ragdoll joints import their pivots, axes and limits from a description. */

#ifndef HAVOK_RAGDOLL_CONSTRAINT_H
#define HAVOK_RAGDOLL_CONSTRAINT_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;

/* The constraint keeps both bodies. Copy the priority, pivots, twist and plane axes, friction and limits.
   The limits are the cone cosine, plane sines and twist angles in radians. */
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *description);

#endif
