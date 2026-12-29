/* Ragdoll joints import their pivots, axes and limits from a description. */

#ifndef PHYSLIB_RAGDOLL_CONSTRAINT_H
#define PHYSLIB_RAGDOLL_CONSTRAINT_H

class c_physlib_ragdoll;
struct s_physlib_ragdoll_description;

/* Copies the priority, pivots, twist and plane axes, friction and limits into the joint, which keeps both bodies.
   The limits are the cone cosine, plane sines and twist angles in radians.
   New friction can change the space that the joint needs in the solver. Import leaves the owning
   simulation island's solver storage totals unchanged.
   c_physlib_ragdoll::set_friction updates them together with the friction. */
void __cdecl physlib_import_ragdoll(c_physlib_ragdoll *object, s_physlib_ragdoll_description const *description);

#endif
