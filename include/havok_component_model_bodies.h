/* Building rigid bodies from a physics model and choosing the main body for the object. */

#ifndef HAVOK_COMPONENT_MODEL_BODIES_H
#define HAVOK_COMPONENT_MODEL_BODIES_H

struct s_havok_component;

/* Builds bodies for active permutations. Outside the active set, all objects except machines are
   forced fixed. all_keyframed leaves fixed bodies and bodies on nodes with bit 0 set unchanged.
   uses_sweep requests swept shapes for movable bodies. A body without a node is preferred as the
   main body, then the lowest node index. Adds joints and returns the highest body level, or zero
   if the model is unavailable. */
long __stdcall havok_component_build_from_model(
	s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep);

#endif
