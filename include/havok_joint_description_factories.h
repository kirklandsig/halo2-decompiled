/* The game fills in hinge and ragdoll snapshots before creating joints from them. */

#ifndef HAVOK_JOINT_DESCRIPTION_FACTORIES_H
#define HAVOK_JOINT_DESCRIPTION_FACTORIES_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;
class c_havok_limited_hinge;
struct s_havok_limited_hinge_description;
class c_havok_hinge;
struct s_havok_hinge_description;

void __cdecl havok_ragdoll_description_initialize(void *storage);

/* A new limited hinge allows a full turn, from minus pi to pi radians, with no friction. */
void __cdecl havok_limited_hinge_description_initialize(void *storage);

void __cdecl havok_hinge_description_initialize(void *storage);
c_havok_ragdoll *__cdecl havok_ragdoll_create(s_havok_ragdoll_description const *description);
c_havok_limited_hinge *__cdecl havok_limited_hinge_create(s_havok_limited_hinge_description const *description);
c_havok_hinge *__cdecl havok_hinge_create(s_havok_hinge_description const *description);

#endif
