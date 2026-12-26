/* Building rigid bodies from a physics model and choosing the main body for the object. */

#ifndef HAVOK_COMPONENT_MODEL_BODIES_H
#define HAVOK_COMPONENT_MODEL_BODIES_H

struct s_havok_component;

/* Builds the bodies and joints for the object's active region permutations. Outside the active set, all
   objects except machines are forced fixed. all_keyframed leaves fixed bodies unchanged and those whose node
   has a flag to keep its motion. uses_sweep requests swept shapes for movable bodies. A body without a node
   is preferred as the main body, then the lowest node index. If the first joint to the world holds
   the chosen body, the component has no main body.
   Returns the highest level among the model's bodies, or zero if the model is unavailable. The model gives
   each body a level. A phantom, a volume that tracks the objects in it and can push them, acts only on a
   range of levels and on level zero. */
long __stdcall havok_component_build_from_model(
	s_havok_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep);

#endif
