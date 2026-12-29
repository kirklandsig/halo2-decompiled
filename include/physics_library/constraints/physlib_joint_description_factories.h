/* These functions set hinge and ragdoll descriptions to their defaults in place and create joints from them.
   The callback tables in physlib_class_descriptors.cpp list them for each of these joint types.
   The axes start at zero. The caller must supply directions before the joint can pass validation. */

#ifndef PHYSLIB_JOINT_DESCRIPTION_FACTORIES_H
#define PHYSLIB_JOINT_DESCRIPTION_FACTORIES_H

class c_physlib_ragdoll;
struct s_physlib_ragdoll_description;
class c_physlib_limited_hinge;
struct s_physlib_limited_hinge_description;
class c_physlib_hinge;
struct s_physlib_hinge_description;

/* Construct a ragdoll description in the supplied storage.
   It starts with zero pivots and axes, no friction and about 30 degrees of twist in either direction. */
void __cdecl physlib_ragdoll_description_initialize(void *storage);

/* Construct a limited hinge description in the supplied storage.
   It allows a full turn, from minus pi to pi radians, with no friction. */
void __cdecl physlib_limited_hinge_description_initialize(void *storage);

/* Clear both pivots, body B's axle and the two directions perpendicular to body A's axle. */
void __cdecl physlib_hinge_description_initialize(void *storage);

c_physlib_ragdoll *__cdecl physlib_ragdoll_create(s_physlib_ragdoll_description const *description);
c_physlib_limited_hinge *__cdecl physlib_limited_hinge_create(s_physlib_limited_hinge_description const *description);
c_physlib_hinge *__cdecl physlib_hinge_create(s_physlib_hinge_description const *description);

#endif
