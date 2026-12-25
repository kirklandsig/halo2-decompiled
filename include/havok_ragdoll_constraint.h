/* Ragdoll joints import their pivots, axes and limits from a description. */

#ifndef HAVOK_RAGDOLL_CONSTRAINT_H
#define HAVOK_RAGDOLL_CONSTRAINT_H

class c_havok_ragdoll;
struct s_havok_ragdoll_description;

/* The import callback in g_havok_ragdoll_callback_table updates an existing joint. */
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *d);

#endif
