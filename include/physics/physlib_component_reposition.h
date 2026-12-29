/* Moves the rigid bodies of a physics component to where its object is now. */

#ifndef PHYSLIB_COMPONENT_REPOSITION_H
#define PHYSLIB_COMPONENT_REPOSITION_H

struct s_physlib_component;

/* Moves the component's bodies with the object. If a joint anchors the component to the world,
   this function rebuilds it instead. A lone body without a model node takes the object's pose
   minus any biped lunge height. Other bodies move together, keeping their relative poses.
   A fixed body stays in place if the locked world defers its removal. */
void __stdcall physlib_component_reposition_bodies(long component_index, s_physlib_component *component);

#endif
