/* Builds the rigid bodies of a physics component from the physics model of its object, and picks the main
   one. */

#ifndef HAVOK_COMPONENT_MODEL_BODIES_H
#define HAVOK_COMPONENT_MODEL_BODIES_H

struct s_havok_component;

/* Builds bodies and joints and returns the highest body level, or zero if the model is unavailable. */
long __stdcall havok_component_build_from_model(
	s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep);

#endif
