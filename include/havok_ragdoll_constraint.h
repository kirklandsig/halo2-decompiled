/* Ragdoll joints import their pivots, axes and limits from a description. */

#ifndef HAVOK_RAGDOLL_CONSTRAINT_H
#define HAVOK_RAGDOLL_CONSTRAINT_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;

/* Copies the priority, pivots, twist and plane axes, friction and limits into the joint, which keeps both bodies.
   The limits are the cone cosine, plane sines and twist angles in radians.
   New friction can change the space that the joint needs in the solver. Import leaves the owning
   simulation island's solver storage totals unchanged.
   c_havok_ragdoll::set_friction updates them together with the friction. */
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *description);

#endif
