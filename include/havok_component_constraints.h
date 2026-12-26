/* Building joints between rigid bodies or anchoring a body to the world. */

#ifndef HAVOK_COMPONENT_CONSTRAINTS_H
#define HAVOK_COMPONENT_CONSTRAINTS_H

struct s_havok_component;
struct s_physics_model_owner;

/* An intact joint needs a first node mapped to a nonfixed body. The second node must map to a
   different body, or both the second node and its mapping must be NONE for a world joint.
   If the first world joint holds the main body,
   the component clears its main body and node indices. */
void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner);

#endif
