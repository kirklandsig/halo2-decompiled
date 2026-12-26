/* Ragdoll joints import their pivots, axes and limits from a description. */

#ifndef HAVOK_RAGDOLL_CONSTRAINT_H
#define HAVOK_RAGDOLL_CONSTRAINT_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;

/* Apply the common joint settings, then copy the pivots, twist and plane axes, angular limits and friction. */
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *description);

#endif
