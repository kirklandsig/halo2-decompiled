/* Building rigid bodies from a physics model and choosing the main body for the object. */

#ifndef PHYSLIB_COMPONENT_MODEL_BODIES_H
#define PHYSLIB_COMPONENT_MODEL_BODIES_H

struct s_physlib_component;

/* Builds bodies and joints for the version of each model region that the object currently uses.
   These versions are called the active region permutations.
   An object outside the active set (its header lacks k_object_header_active) gets only fixed bodies,
   unless it is a machine. all_fixed makes every body fixed and overrides all_keyframed.
   all_keyframed makes bodies follow prescribed motion. It leaves fixed bodies unchanged and lets
   bodies keep their motion if their node has a flag for it.
   uses_sweep requests shapes that test the space movable bodies cross in one tick.
   The main body supplies the object's pose. The first model body in each group determines its
   node. A group without a node wins, otherwise the lowest node index wins. If the first joint
   to the world holds the chosen body, the component has no main body.
   Returns the highest level among the model bodies used, or zero if the model is unavailable.
   The model gives each body a level. A phantom, a volume that tracks the objects in it and can
   push them, acts only on a range of levels and on level zero. */
long __stdcall physlib_component_build_from_model(
	s_physlib_component *component, bool all_fixed, bool all_keyframed, bool uses_sweep);

#endif
