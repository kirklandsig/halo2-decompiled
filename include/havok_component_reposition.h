/* Moves the rigid bodies of a physics component to where its object is now. */

#ifndef HAVOK_COMPONENT_REPOSITION_H
#define HAVOK_COMPONENT_REPOSITION_H

struct s_havok_component;

/* Moves the component's bodies with the object. If a joint anchors the component to the world,
   this function rebuilds it instead. A lone body without a model node takes the object's pose
   minus any biped lunge height. Other bodies move together, keeping their relative poses. */
void __stdcall havok_component_reposition_bodies(long component_index, s_havok_component *component);

#endif
