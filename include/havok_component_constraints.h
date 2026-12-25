/* Turns intact physics model joints into constraints between rigid bodies or between a body and the fixed
   world. */

#ifndef HAVOK_COMPONENT_CONSTRAINTS_H
#define HAVOK_COMPONENT_CONSTRAINTS_H

struct s_havok_component;
struct s_physics_model_owner;

/* An intact joint needs a nonfixed first body and a different second body. For a world joint, both the
   second node and its body mapping must be NONE. */
void __stdcall havok_component_build_constraints(s_havok_component *component, s_physics_model_owner *owner);

#endif
