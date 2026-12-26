/* Building joints between rigid bodies or anchoring a body to the world. */

#ifndef HAVOK_COMPONENT_CONSTRAINTS_H
#define HAVOK_COMPONENT_CONSTRAINTS_H

struct s_havok_component;
struct s_physics_model_owner;

/* Skips broken joints, fixed first bodies and pairs that map to the same body. A world joint needs
   both the second node and its body mapping to be NONE. If the first world joint holds the main body,
   the component clears its main body and node indices. */
void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner);

#endif
